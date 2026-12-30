//go:build windows

package fxsound

import (
	"bytes"
	"context"
	"os/exec"
	"strings"
	"sync"
	"syscall"
	"time"
)

// spawnMu serializes every invocation of FxSound.exe/fxdiag.exe this
// package makes. Several code paths -- a resource read of fxsound://status,
// a write tool's own EnsureRunning/ReadStatus precondition check, and
// EnsureRunning's readiness poll -- can all want to spawn "FxSound.exe
// --status" (or send a settings change) around the same time if two MCP
// tool calls happen concurrently. Without serialization, two overlapping
// invocations could race on status.json: one call's mtime-poll could pick
// up a write caused by the OTHER call, misattributing it as its own
// command taking effect. Holding this lock for the full spawn-to-exit
// duration of each call (not just while starting the process) makes every
// interaction with the app atomic from this server's point of view.
var spawnMu sync.Mutex

// runProcess actually starts and waits for a process; it's a package
// variable so tests can substitute a counting stub to verify how many
// times a real spawn would occur, without launching one.
var runProcess = func(ctx context.Context, exePath string, args []string, stdout, stderr *bytes.Buffer) error {
	cmd := exec.CommandContext(ctx, exePath)
	cmd.SysProcAttr = &syscall.SysProcAttr{CmdLine: buildRawCmdLine(exePath, args)}
	cmd.Stdout = stdout
	cmd.Stderr = stderr
	return cmd.Run()
}

// buildRawCmdLine assembles the exact literal command-line string the
// child process will see via GetCommandLineW(), bypassing Go's normal
// per-argument escaping.
//
// This matters because FxController.cpp's applyConfig (and initConfig, on
// a cold start) doesn't receive its command line as parsed argv -- JUCE's
// JUCEApplicationBase::getCommandLineParameters() (juce_ApplicationBase.cpp)
// re-derives it from the raw, unprocessed tail of GetCommandLineW() via
// CharacterFunctions::findEndOfToken, and FxController re-tokenizes that
// raw string itself via StringArray::fromTokens. That tokenizer
// (findEndOfToken, juce_CharacterFunctions.h) is a simple quote-toggling
// state machine with NO backslash-escape awareness: a `"` always flips in
// or out of a quoted region, full stop. Go's default argv-to-command-line
// escaping (syscall.escapeArg) assumes the opposite -- standard MSVCRT
// argv-splitting semantics, where `\"` is an escaped literal quote -- so
// letting Go auto-escape an argument already containing our own quote
// characters (from BuildCommandLine) corrupts it: e.g. a value like
// `"Speakers (2- Realtek(R) Audio)"` arrives at FxSound with a stray
// literal backslash and gets truncated at the first space, because JUCE's
// tokenizer sees `\` as an ordinary character and `"` as a real
// quote-region toggle it didn't expect there.
//
// The fix is to never go through Go's per-argument escaping for this
// executable: build the whole command line ourselves, with a single,
// unescaped pair of quotes around any token containing whitespace
// (matching what BuildCommandLine already produces for flag values, and
// applied here to the executable path too, since an install path like
// "C:\Program Files\FxSound LLC\FxSound\FxSound.exe" contains a space and
// JUCE's tokenizer must also see it quoted to skip over it correctly as
// argument 0).
func buildRawCmdLine(exePath string, args []string) string {
	head := exePath
	if strings.ContainsAny(head, " \t") {
		head = `"` + head + `"`
	}
	parts := append([]string{head}, args...)
	return strings.Join(parts, " ")
}

// Run executes exePath with args, waiting up to timeout for it to exit, and
// returns its captured stdout.
//
// Executables in this package are expected to exit quickly: fxdiag.exe
// always returns promptly, and FxSound.exe invocations either become the
// running instance's startup (for a cold launch with no status/query
// flags) or forward their command line to an already-running instance over
// a Windows message broadcast and exit almost immediately. The timeout
// guards against a hang, not a normal slow response.
func Run(ctx context.Context, timeout time.Duration, exePath string, args ...string) (stdout string, err error) {
	if exePath == "" {
		return "", newError(ErrKindAppNotFound, nil, "executable path not resolved (see fxsound.Locate)")
	}

	spawnMu.Lock()
	defer spawnMu.Unlock()

	return runLocked(ctx, timeout, exePath, args...)
}

// runLocked is Run for callers that already hold spawnMu, because they need
// the running-instance check and the spawn that relies on it to be atomic.
func runLocked(ctx context.Context, timeout time.Duration, exePath string, args ...string) (stdout string, err error) {
	ctx, cancel := context.WithTimeout(ctx, timeout)
	defer cancel()

	var out, stderr bytes.Buffer
	runErr := runProcess(ctx, exePath, args, &out, &stderr)
	if runErr != nil {
		if ctx.Err() == context.DeadlineExceeded {
			return "", newError(ErrKindTimeout, nil, "%s timed out after %s", exePath, timeout)
		}
		return "", newError(ErrKindUnknown, runErr, "%s failed (stderr: %s)", exePath, stderr.String())
	}
	return out.String(), nil
}

// startProcess starts a process without waiting for it to exit; a package
// variable for the same reason as runProcess.
//
// Deliberately takes no context: a cold launch becomes the persistent,
// long-running FxSound instance, and must not be killed just because the
// caller's request context is later canceled (e.g. once an MCP tool call
// that triggered the launch returns).
var startProcess = func(exePath string, args []string) error {
	cmd := exec.Command(exePath)
	cmd.SysProcAttr = &syscall.SysProcAttr{CmdLine: buildRawCmdLine(exePath, args)}
	return cmd.Start()
}

// forwardToRunning sends args to the running FxSound instance, or reports
// sent=false without spawning anything if there isn't one.
//
// The check matters because FxSound.exe has no "only if running" mode: with
// no instance to forward to, the spawned process becomes FxSound itself. A
// status read would start the app the user just closed, and Run's timeout
// would then kill it. Checking under spawnMu keeps a concurrent Exit from
// closing FxSound between the check and the spawn.
func forwardToRunning(ctx context.Context, timeout time.Duration, exePath string, args ...string) (sent bool, err error) {
	if exePath == "" {
		return false, newError(ErrKindAppNotFound, nil, "executable path not resolved (see fxsound.Locate)")
	}

	spawnMu.Lock()
	defer spawnMu.Unlock()

	running, err := fxSoundRunning()
	if err != nil || !running {
		return false, err
	}
	_, err = runLocked(ctx, timeout, exePath, args...)
	return err == nil, err
}

// forwardOrLaunch sends args to the running FxSound instance or, if there
// isn't one, starts FxSound with them as the persistent instance. Both are
// decided by a single check under spawnMu, so args always go somewhere.
func forwardOrLaunch(ctx context.Context, timeout time.Duration, exePath string, args ...string) (started bool, err error) {
	if exePath == "" {
		return false, newError(ErrKindAppNotFound, nil, "executable path not resolved (see fxsound.Locate)")
	}

	spawnMu.Lock()
	defer spawnMu.Unlock()

	running, err := fxSoundRunning()
	if err != nil {
		return false, err
	}
	if running {
		_, err := runLocked(ctx, timeout, exePath, args...)
		return false, err
	}
	return launchLocked(exePath, args...)
}

// launchIfNotRunning starts FxSound with no arguments, unless it is already
// running, in which case it reports started=false.
func launchIfNotRunning(exePath string) (started bool, err error) {
	if exePath == "" {
		return false, newError(ErrKindAppNotFound, nil, "executable path not resolved (see fxsound.Locate)")
	}

	spawnMu.Lock()
	defer spawnMu.Unlock()

	running, err := fxSoundRunning()
	if err != nil || running {
		return false, err
	}
	return launchLocked(exePath)
}

// launchLocked starts FxSound as the persistent instance. The caller must
// hold spawnMu and have checked that FxSound isn't running.
func launchLocked(exePath string, args ...string) (started bool, err error) {
	if err := startProcess(exePath, args); err != nil {
		return false, newError(ErrKindRequiresRunningInstance, err, "launch FxSound.exe")
	}
	return true, nil
}
