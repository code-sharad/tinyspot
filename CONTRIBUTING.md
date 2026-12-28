# Contributing to TinySpot

Start with the [build instructions](README.md#build-and-run). Use a small
example in an issue to discuss new search sources or interaction changes.
For a bug fix, include a regression test when practical.

1. Fork the repository and create a topic branch from `main`.
2. Read the [architecture](docs/ARCHITECTURE.md) for provider, privacy or IPC changes.
   Check the [roadmap](docs/ROADMAP.md) before starting milestone work.
3. Keep changes focused and update the user-facing documentation where behavior changes.
4. Run the checks below and describe the results in your pull request.

```bash
./bin/test
/usr/lib/qt6/bin/qmllint --unqualified disable src/Main.qml src/SettingsView.qml
git diff --check
```

The Release build should be warning-free. The offscreen suites need no live
compositor. For manual checks, stop any existing TinySpot daemon first and run
`./build/tinyspot serve --sample --no-tray` to use the built-in dataset.

- **Input, focus or visibility** changes need the [Hyprland checklist](docs/HYPRLAND-CHECKLIST.md).
- **Memory or latency** changes need comparable before and after measurements using the
  [performance guide](docs/PERFORMANCE.md). Label frame swaps as a proxy for presentation.
- **Actions and IPC** must keep queries as data, use structured arguments and allowlisted
  controls, and preserve the private socket and bounded messages.

Use sample data for screenshots. Follow the [code of conduct](CODE_OF_CONDUCT.md)
and [report security problems privately](SECURITY.md).
