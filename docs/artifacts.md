# Latest native build outputs

The `native-builds` GitHub Actions workflow publishes the latest successful
main-branch build for each platform/architecture. Open the latest run at
https://github.com/x93008/mote/actions/workflows/ci.yml and choose its artifact.
These are downloadable build outputs, not the Conan dependency cache.

Each artifact contains a `.tar.gz` archive and its SHA-256 checksum. Extract
the downloaded Actions zip first, then extract the tar archive:

```sh
tar -xzf mote-Linux-X64.tar.gz
```

Use the matching filename on Windows/macOS. The tar preserves executable
permissions on Unix systems. The extracted `mote/` directory contains:

```text
include/mote/       Public headers
lib/               Native static libraries and CMake package files
examples/          Window, browser and IPC demo executables
manifest.json      Source commit, platform, runner image and file checksums
README.md          These instructions
```

Windows examples also include `WebView2Loader.dll` and the Microsoft SDK
license beside the executables. The browser runtime itself is not bundled.

## Run the examples

In a graphical desktop session, run one of:

```sh
./mote/examples/mote_window_demo
./mote/examples/mote_browser_demo https://example.com
./mote/examples/mote_ipc_demo
```

On Windows, use the corresponding `.exe` files in the same directory.
The IPC demo embeds its HTML and needs no external frontend files.

Required runtimes:

- Windows: the matching architecture, Microsoft WebView2 Runtime, and the
  Microsoft Visual C++ runtime corresponding to the build toolchain.
- macOS: the matching architecture and a compatible macOS version. These CI
  binaries are unsigned/not notarized and are not production installers.
- Linux: GTK 3 and WebKitGTK 4.1, plus a compatible glibc/libstdc++ baseline.
  A binary built on Ubuntu 24.04 is not guaranteed to run on older distributions.

The manifest records the runner environment. Libraries are native build
outputs, not universally portable binaries. CMake consumers still need the
platform dependencies described in the repository README and Conan recipes.

## Retention

Only successful main-branch jobs publish artifacts. After a new archive is
uploaded, cleanup removes older archives of the same platform/architecture
from this workflow. Failed builds keep the previous usable archive. Pull
requests do not publish or delete artifacts. GitHub also expires artifacts
after 90 days; storage remains subject to the account's included allowance.
