# Included code

Only the files that CiOpt needs to build are kept here.

| Folder | Project | Copied from |
|---|---|---|
| `tree-sitter/` | [Tree-sitter](https://github.com/tree-sitter/tree-sitter) | commit `65b5b03`, July 2026, before version 0.27.0 |
| `tree-sitter-c/` | [Tree-sitter C grammar](https://github.com/tree-sitter/tree-sitter-c) | version 0.24.2, commit `b780e47` |

To update, copy these from a new release, then run `make test-debug`:

- `tree-sitter`: `LICENSE`, `lib/LICENSE`, `lib/include/`, `lib/src/`
- `tree-sitter-c`: `LICENSE`, `src/parser.c`, `src/tree_sitter/`
