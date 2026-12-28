# Agent workflow

[Repository instructions](../AGENTS.md)

Use these preferences when the task calls for delegation and the active harness supports the requested workflow.

## Model preferences

- Prefer Gemini Helium (High) for coordination, integration, and final verification. GPT-6.2 Sol and GPT-6.3 Astra are alternatives when available.
- Prefer `deepseek-v4.1-flash` for independent tasks through a configured OpenCode Go installation. In Antigravity, `flash` is an option when built-in subagents cannot select an external provider. Identify the model used when reporting delegated work.

## Splitting work

A small edit usually needs one owner. Parallel work fits independent adapters with agreed interfaces, fixture generators, targeted tests, and read-only reviews. If several slices can run independently, use the harness’s supported parallel workflow and assign one writer per file.

Keep layer-shell focus and input behavior, ranking, QML rendering, dependencies, and shared interface changes with the integration owner. That owner reviews the combined diff and runs the project’s applicable checks, including live Hyprland verification when relevant.
