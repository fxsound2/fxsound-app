package fxsound

import (
	"bytes"
	"context"
	"errors"
	"slices"
	"testing"
	"time"
)

var fakePaths = &Paths{FxSoundExe: `C:\fake\FxSound.exe`}

// stubRunning simulates whether FxSound is open.
func stubRunning(t *testing.T, running func() bool) {
	t.Helper()
	orig := fxSoundRunning
	fxSoundRunning = func() (bool, error) { return running(), nil }
	t.Cleanup(func() { fxSoundRunning = orig })
}

// stubSpawns records both kinds of spawn without starting anything. onRun
// is called for each forwarded command.
func stubSpawns(t *testing.T, onRun func(args []string)) (runs, starts *[][]string) {
	t.Helper()
	runs, starts = &[][]string{}, &[][]string{}
	origRun, origStart := runProcess, startProcess
	runProcess = func(_ context.Context, _ string, args []string, _, _ *bytes.Buffer) error {
		*runs = append(*runs, args)
		if onRun != nil {
			onRun(args)
		}
		return nil
	}
	startProcess = func(_ string, args []string) error {
		*starts = append(*starts, args)
		return nil
	}
	t.Cleanup(func() { runProcess, startProcess = origRun, origStart })
	return runs, starts
}

func setExitPolling(t *testing.T, total, tick time.Duration) {
	t.Helper()
	origTotal, origTick := exitPollTotal, exitPollTick
	exitPollTotal, exitPollTick = total, tick
	t.Cleanup(func() { exitPollTotal, exitPollTick = origTotal, origTick })
}

func wantKind(t *testing.T, err error, kind ErrorKind) {
	t.Helper()
	var fxErr *Error
	if !errors.As(err, &fxErr) || fxErr.Kind != kind {
		t.Fatalf("error = %v, want kind %v", err, kind)
	}
}

func TestExitWaitsForProcessToEnd(t *testing.T) {
	setExitPolling(t, exitPollTotal, time.Millisecond)

	sent, checksAfterSend := false, 0
	stubRunning(t, func() bool {
		if !sent {
			return true
		}
		checksAfterSend++
		return checksAfterSend < 3 // still closing for the first two checks
	})
	runs, starts := stubSpawns(t, func([]string) { sent = true })

	wasRunning, err := Exit(context.Background(), fakePaths)
	if err != nil || !wasRunning {
		t.Fatalf("Exit = %v, %v; want true, nil", wasRunning, err)
	}
	if len(*runs) != 1 || !slices.Equal((*runs)[0], []string{"--exit"}) || len(*starts) != 0 {
		t.Errorf("runs = %v, starts = %v; want exactly one --exit", *runs, *starts)
	}
	if checksAfterSend != 3 {
		t.Errorf("returned after %d checks, before the process had ended", checksAfterSend)
	}
}

// A cold "FxSound.exe --exit" starts FxSound, so nothing may be spawned.
func TestExitWhenNotRunningSpawnsNothing(t *testing.T) {
	stubRunning(t, func() bool { return false })
	runs, starts := stubSpawns(t, nil)

	wasRunning, err := Exit(context.Background(), fakePaths)
	if err != nil || wasRunning {
		t.Fatalf("Exit = %v, %v; want false, nil", wasRunning, err)
	}
	if len(*runs)+len(*starts) != 0 {
		t.Errorf("spawned runs = %v, starts = %v", *runs, *starts)
	}
}

// FxSound versions without --exit just keep running.
func TestExitTimesOutIfStillRunning(t *testing.T) {
	setExitPolling(t, 10*time.Millisecond, time.Millisecond)
	stubRunning(t, func() bool { return true })
	stubSpawns(t, nil)

	_, err := Exit(context.Background(), fakePaths)
	wantKind(t, err, ErrKindTimeout)
}

// A canceled call must not be reported as an FxSound version problem.
func TestExitCanceledWhileWaiting(t *testing.T) {
	ctx, cancel := context.WithCancel(context.Background())
	stubRunning(t, func() bool { return true })
	stubSpawns(t, func([]string) { cancel() })

	_, err := Exit(ctx, fakePaths)
	wantKind(t, err, ErrKindUnknown)
	if !errors.Is(err, context.Canceled) {
		t.Errorf("error = %v, want it to wrap context.Canceled", err)
	}
}

// If sending --exit fails, the result depends on whether FxSound closed.
func TestExitCommandFails(t *testing.T) {
	for _, closed := range []bool{true, false} {
		sent := false
		stubRunning(t, func() bool { return !sent || !closed })
		stubSpawns(t, nil)
		runProcess = func(context.Context, string, []string, *bytes.Buffer, *bytes.Buffer) error {
			sent = true
			return errors.New("exit status 1")
		}

		_, err := Exit(context.Background(), fakePaths)
		if gotErr := err != nil; gotErr == closed {
			t.Errorf("FxSound closed = %v: error = %v", closed, err)
		}
	}
}

func TestReadStatusWhenNotRunningSpawnsNothing(t *testing.T) {
	stubRunning(t, func() bool { return false })
	runs, starts := stubSpawns(t, nil)

	_, err := ReadStatus(context.Background(), fakePaths)
	wantKind(t, err, ErrKindRequiresRunningInstance)
	if len(*runs)+len(*starts) != 0 {
		t.Errorf("spawned runs = %v, starts = %v", *runs, *starts)
	}
}

// When FxSound is closed, a setting it accepts at startup must go to a
// launch that is left running, not to Run, which kills it on timeout.
func TestApplyColdStartLaunchesDetached(t *testing.T) {
	stubRunning(t, func() bool { return false })
	runs, starts := stubSpawns(t, nil)

	// Canceled up front: only the launch is of interest, not the wait for a
	// process that this test never really starts.
	ctx, cancel := context.WithCancel(context.Background())
	cancel()
	_ = Apply(ctx, fakePaths, map[string]string{"power": "1"}, false)

	if len(*runs) != 0 || len(*starts) != 1 || !slices.Equal((*starts)[0], []string{"--power=1"}) {
		t.Errorf("runs = %v, starts = %v; want one detached --power=1", *runs, *starts)
	}
}

// If FxSound is started by something else while Apply is deciding what to
// do, the flags must still be delivered rather than silently dropped.
func TestApplyDeliversFlagsIfFxSoundStartsMeanwhile(t *testing.T) {
	ctx, cancel := context.WithCancel(context.Background())
	defer cancel()
	checks := 0
	stubRunning(t, func() bool { checks++; return checks > 1 })
	runs, starts := stubSpawns(t, nil)
	record := startProcess
	startProcess = func(exePath string, args []string) error {
		defer cancel() // skip waiting for readiness
		return record(exePath, args)
	}

	_ = Apply(ctx, fakePaths, map[string]string{"power": "1"}, false)

	if !slices.ContainsFunc(append(*runs, *starts...), func(args []string) bool {
		return slices.Equal(args, []string{"--power=1"})
	}) {
		t.Errorf("--power=1 was never sent: runs = %v, starts = %v", *runs, *starts)
	}
}
