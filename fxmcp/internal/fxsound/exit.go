package fxsound

import (
	"context"
	"time"
)

// Package variables so tests don't have to wait out the real budget.
var (
	exitPollTotal = 10 * time.Second
	exitPollTick  = 200 * time.Millisecond
)

// Exit closes the running FxSound instance (--exit) and waits for its
// process to end, since the command itself returns before FxSound has
// finished closing. FxSound autosaves a modified preset on the way out.
//
// It reports wasRunning=false, and spawns nothing, if FxSound isn't running:
// a cold "FxSound.exe --exit" ignores the flag and starts FxSound instead.
//
// spawnMu is held until the process is gone, so no other command can be
// sent to an instance that is shutting down.
func Exit(ctx context.Context, paths *Paths) (wasRunning bool, err error) {
	if paths.FxSoundExe == "" {
		return false, newError(ErrKindAppNotFound, nil, "executable path not resolved (see fxsound.Locate)")
	}

	spawnMu.Lock()
	defer spawnMu.Unlock()

	running, err := fxSoundRunning()
	if err != nil || !running {
		return false, err
	}

	if _, err := runLocked(ctx, applyConfigTimeout, paths.FxSoundExe, "--exit"); err != nil {
		return true, err
	}

	if err := pollUntil(ctx, exitPollTotal, exitPollTick, func() (bool, error) {
		running, err := fxSoundRunning()
		return !running, err
	}); err != nil {
		return true, newError(ErrKindTimeout, err,
			"FxSound.exe is still running after --exit (versions before 1.2.19 don't support it)")
	}
	return true, nil
}
