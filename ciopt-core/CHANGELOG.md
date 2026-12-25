# Change Log

All notable changes to the "ciopt-core" extension will be documented in this file.

Check [Keep a Changelog](http://keepachangelog.com/) for recommendations on how to structure this file.

## [0.1.1] - 2026-12-25

### Changed

- The extension is now listed as **CiOpt: C Complexity Analyzer**, with a clearer description and tags. The command name is the same
- Shorter README and smaller images

## [0.1.0] - 2026-12-24

### Fixed

- Functions rated INFO or WARNING were missing from the report
- Failures were shown as a finished analysis
- Text from the analyzed project was not escaped in the report
- VS Code froze during analysis; it can now be cancelled
- Unsaved changes were ignored

### Changed

- All findings of a function are shown, each with its suggestion
- One report panel is reused and opens beside the code
- C++ files are no longer offered for analysis

## [0.0.4]

- Initial release
