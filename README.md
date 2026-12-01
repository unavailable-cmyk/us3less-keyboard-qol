# Us3less Keyboard QOL

A visual keyboard and controller keybind manager for Geometry Dash. Open it with **Ctrl+Alt+Shift** or a **left-stick click**. See [about.md](about.md) for controls and [changelog.md](changelog.md) for release notes.

## Install

Grab the `.geode` file from [GitHub Releases](https://github.com/unavailable-cmyk/us3less-keyboard-qol/releases) and install it with Geode. The desktop beta targets Geometry Dash 2.2091 with Geode 6.0.0.

## Build

Set up the [Geode SDK and CLI](https://docs.geode-sdk.org/getting-started/sdk), then run `geode build` from the repository root. The CMake build invokes the Geode CLI to create `us3lesscreator.useless-keyboard-qol.geode`. The GitHub Actions workflow builds Windows and both macOS architectures and merges them into one package.
