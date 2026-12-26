package main

import (
	"context"
	"encoding/json"
	"os"
	"testing"
	"time"

	"github.com/modelcontextprotocol/go-sdk/mcp"

	"fxmcp/internal/fxsound"
)

// TestExitLifecycle closes the real, running FxSound through fxsound_exit
// and starts it again with a setting tool. It is opt-in because it
// interrupts the user's audio: set FXMCP_TEST_EXIT=1. The running FxSound
// must support --exit (1.2.19 or later). FxSound is restarted from the
// location fxmcp resolves, normally the installed copy.
func TestExitLifecycle(t *testing.T) {
	if os.Getenv("FXMCP_TEST_EXIT") != "1" {
		t.Skip("closes FxSound; set FXMCP_TEST_EXIT=1 to run")
	}
	if !fxSoundRunning(t) {
		t.Skip("FxSound.exe is not running")
	}
	paths, err := fxsound.Locate()
	if err != nil {
		t.Fatalf("Locate: %v", err)
	}
	baseline, err := fxsound.ReadStatus(context.Background(), paths)
	if err != nil {
		t.Fatalf("read baseline status: %v", err)
	}

	session, ctx, cleanup := connectTestSession(t, 90*time.Second)
	defer cleanup()

	callToolOK(t, session, ctx, "fxsound_exit", nil)
	if fxSoundRunning(t) {
		t.Fatal("fxsound_exit returned while FxSound.exe was still running")
	}

	// Neither checking on FxSound nor closing it again may reopen it.
	callToolExpectError(t, session, ctx, "fxsound_get_status", nil)
	res, err := session.CallTool(ctx, &mcp.CallToolParams{Name: "fxsound_exit"})
	if err != nil || res.IsError {
		t.Fatalf("second fxsound_exit: err=%v result=%+v", err, res)
	}
	var out applyResultDTO
	if err := json.Unmarshal([]byte(textContent(t, res)), &out); err != nil {
		t.Fatalf("unmarshal: %v", err)
	}
	if out.Applied {
		t.Errorf("second fxsound_exit: applied = true, want false (%s)", out.Detail)
	}
	time.Sleep(2 * time.Second)
	if fxSoundRunning(t) {
		t.Fatal("FxSound.exe was started again by a status read or a repeated exit")
	}

	// A setting tool starts FxSound, and it must outlive the 5s command
	// timeout rather than being killed by it.
	callToolOK(t, session, ctx, "fxsound_set_power", map[string]any{"on": baseline.Power})
	time.Sleep(7 * time.Second)
	if !fxSoundRunning(t) {
		t.Fatal("FxSound.exe did not stay running after being started by fxsound_set_power")
	}
	after := freshStatus(t, ctx, paths)
	if after.Power != baseline.Power || after.SelectedPreset != baseline.SelectedPreset {
		t.Errorf("after restart: power=%v preset=%q, want power=%v preset=%q",
			after.Power, after.SelectedPreset, baseline.Power, baseline.SelectedPreset)
	}
}

func fxSoundRunning(t *testing.T) bool {
	t.Helper()
	running, err := fxsound.IsFxSoundRunning()
	if err != nil {
		t.Fatalf("IsFxSoundRunning: %v", err)
	}
	return running
}
