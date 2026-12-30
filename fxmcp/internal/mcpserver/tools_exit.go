package mcpserver

import (
	"context"

	"github.com/modelcontextprotocol/go-sdk/mcp"

	"fxmcp/internal/fxsound"
)

func (a *App) registerExitTool(s *mcp.Server) {
	mcp.AddTool(s, &mcp.Tool{
		Name: "fxsound_exit",
		Description: "Closes the FxSound application, like Exit in its tray menu, and waits for it to finish " +
			"closing. Audio enhancement stops until FxSound is started again. A modified preset is saved " +
			"automatically first. Does nothing if FxSound isn't running. Only use this when the user asks to " +
			"close or quit FxSound; to just turn the audio processing off, use fxsound_set_power. Afterwards, " +
			"most other fxsound_ tools that change settings start FxSound again, so don't call them unless the " +
			"user wants it reopened.",
		Annotations: &mcp.ToolAnnotations{DestructiveHint: boolPtr(true), IdempotentHint: true},
	}, a.toolExit)
}

func (a *App) toolExit(ctx context.Context, _ *mcp.CallToolRequest, _ any) (*mcp.CallToolResult, applyResult, error) {
	wasRunning, err := fxsound.Exit(ctx, a.Paths)
	if err != nil {
		return nil, applyResult{}, err
	}
	if !wasRunning {
		return nil, applyResult{Applied: false, Detail: "FxSound was not running"}, nil
	}
	return nil, applyResult{Applied: true, Detail: "FxSound closed"}, nil
}
