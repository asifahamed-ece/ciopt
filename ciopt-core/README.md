<p align="center">
  <img src="https://raw.githubusercontent.com/asifahamed-ece/ciopt/main/ciopt-core/images/CiOpt_Logo1.png" alt="CiOpt-Core Logo" width="180" />
</p>

<p align="center">
  <img src="https://img.shields.io/badge/version-0.1.0-blue" alt="Version" />
  <img src="https://img.shields.io/badge/VS%20Code-Extension-007ACC?logo=visualstudiocode&logoColor=white" alt="VS Code Extension" />
  <img src="https://img.shields.io/badge/Low%20Level-Coder%20❤️-1A1A2E?logo=c&logoColor=white" alt="Low Level Coder" />
  <img src="https://img.shields.io/badge/11-00599C?logo=c" alt="C11" />
  <img src="https://img.shields.io/badge/parser-Tree--sitter-blueviolet?logo=github" alt="Tree-sitter" />
  <img src="https://img.shields.io/badge/license-MIT-green" alt="MIT" />
</p>

<h1 align="center">CiOpt-Core</h1>
<p align="center"><b>The C Code Complexity &amp; Optimization Companion for VS Code</b></p>
<p align="center"><i>"Analyze. Detect. Accelerate."</i></p>
<p align="center">Developed by <a href="https://github.com/asifahamed-ece">Asif Ahamed</a></p>

---

**CiOpt-Core** shows the Big-O complexity of every function in a C file, along with costly or unsafe patterns and unreachable code. It runs the [CiOpt](https://github.com/asifahamed-ece/ciopt) engine, which reads your code **without compiling or running it**.

---

## ✨ Features

| Feature | Description |
| --- | --- |
| One-click analysis | Right-click a C file and choose **CiOpt-Core: Analyze This File** |
| Big-O estimation | From `O(1)` to `O(n!)` for each function, with the reasons and a confidence value |
| Patterns | `gets()`, `strcat` in loops, `strlen` in loop conditions, `realloc` on every pass |
| Unreachable code | Statements after `return`, `break`, `goto`, `exit()` and endless loops |
| Private | Everything runs on your computer |

---

## How to Use

1. Open a `.c` or `.h` file.
2. **Right-click** in the editor and select **CiOpt-Core: Analyze This File**.
3. The report opens beside your code, with the most serious functions first.

Unsaved changes are saved before the file is analyzed.

---

## 📸 Extension Usage Preview

<p align="center">
  <img src="https://raw.githubusercontent.com/asifahamed-ece/ciopt/main/ciopt-core/images/Usage_Extension.png" alt="Right-Click Anywhere on Ediotr to Use" width="85%" />
</p>

--- 

<p align="center"> 
  <img src="https://raw.githubusercontent.com/asifahamed-ece/ciopt/main/ciopt-core/images/CiOpt_Warn_Suggestion.png" alt="CiOpt-Core VS Code UI Preview" width="85%" />
</p>

---

## 🛠️ Requirements

- Visual Studio Code **1.125.0** or newer.
- A package that contains the engine for your system. The extension tells you if it is missing; you can then [build it from source](#️-building-from-source).

C++ files are not supported.

---

## 🏗️ Building from Source

If you want to hack on the extension itself:

```bash
git clone https://github.com/asifahamed-ece/ciopt.git
cd ciopt/ciopt-core
npm ci

# Build the bundled C engine first
cd engine && make && cd ..

# Launch the Extension Development Host
# (open this folder in VS Code and press F5)

# Run the tests
npm test

# Package a .vsix for the platform you are on (stops if the engine is missing)
npm install -g @vscode/vsce
vsce package --target linux-x64
```

---

## 🤝 Contributing

Contributions, issues, and feature requests are welcome. Open an issue or a pull request on the [main repository](https://github.com/asifahamed-ece/ciopt). Please read our [Code of Conduct](https://github.com/asifahamed-ece/ciopt/blob/main/CODE_OF_CONDUCT.md) before participating.

---

## 📄 License

This project is licensed under the **MIT License** — see the [LICENSE](LICENSE) file for details.

---

## 🌟 Acknowledgments

- **[FiOpt](https://github.com/ahamedfaisal-dot/fiops)** by [Ahamed Faisal](https://github.com/ahamedfaisal-dot) — the original Python complexity analyzer that inspired CiOpt.
- **[Tree-sitter](https://tree-sitter.github.io/)** — the parsing library that makes CiOpt possible.

---

<p align="center">
  <b>CiOpt-Core</b> — Stop shipping slow code.<br>
  <sub>Built with ❤️ for the C developer community.</sub>
</p>

<p align="center">
  <img src="https://img.shields.io/badge/C%20Standard-C11-blue?logo=c" alt="C11" />
  <img src="https://img.shields.io/badge/Parser-Tree--sitter-orange?logo=github" alt="Tree-sitter" />
  <img src="https://img.shields.io/badge/Made%20with-%E2%9D%A4-red" alt="Made with love" />
</p>
