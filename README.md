# Bionic Arm Vision Starter

A ready-to-code Windows C++17/OpenCV project. The first milestone is deliberately
simple and testable: open a webcam, display live video, and provide a clean place
to add 21-point hand-landmark detection later.


media pipe 1.2.3 is also implemented to the production of this bionic arm!

## What is already wired

- OpenCV webcam capture with useful camera errors
- FPS/status overlay and keyboard controls
- A 21-landmark hand data model and drawing code
- An `IHandTracker` interface where the real detector will plug in
- Automatic MSVC/Visual Studio discovery
- Automatic OpenCV discovery for common locations, including
  `%USERPROFILE%\Downloads\opencv\build` and `build/x64/vc16`
- Automatic copying of OpenCV DLLs beside the program
- VS Code build task and Visual Studio debugger configuration

The current `NullHandTracker` is a scaffold, not a trained detector. OpenCV does
not include hand landmarks by itself; a model/runtime (for example MediaPipe,
ONNX Runtime, or OpenCV DNN with a compatible model) is the next stage.

## One-time requirements

1. **Visual Studio 2019/2022 or Build Tools** with the **Desktop development
   with C++** workload. Include MSVC x64, a Windows SDK, and C++ CMake tools.
2. **VS Code** with the recommended Microsoft **C/C++** and **CMake Tools**
   extensions. VS Code will offer these when this folder opens.
3. **OpenCV for Windows**. Its folder should contain:

   ```text
   opencv/
     build/
       OpenCVConfig.cmake
       x64/vc16/bin/...
   ```

`vc16` is the Visual Studio 2019 binary set. It is normally ABI-compatible with
the VS 2022 compiler, but matching OpenCV and compiler versions is safest if a
third-party build behaves differently.

## Fastest build and run

1. In VS Code, choose **File > Open Folder** and select this `BionicArm` folder.
   Do not open only `main.cpp`.
2. Press **Ctrl+Shift+B**. The default build task runs the detection script,
   configures CMake for x64 MSVC, and builds Debug.
3. Press **F5** to build again if needed and start under the debugger.

You do **not** need to use `CMake: Select a Kit` for this workflow.

When the camera window opens:

- `Q` or `Esc`: quit
- `M`: mirror/unmirror
- `H`: hide/show help

## If OpenCV is not in a standard location

Open the VS Code Command Palette with **Ctrl+Shift+P**, choose
**Tasks: Run Task**, then choose:

```text
Bionic Arm: Configure (choose OpenCV folder)
```

Paste any of these; the script will locate `OpenCVConfig.cmake` around it:

```text
C:\opencv
C:\opencv\build
C:\opencv\build\x64\vc16\bin
```

Then press **Ctrl+Shift+B** again.

Equivalent PowerShell commands from this folder are:

```powershell
.\scripts\configure.ps1 -OpenCVRoot "D:\your-folder\opencv"
.\scripts\build.ps1 -Configuration Debug
.\scripts\run.ps1 -Configuration Debug -Camera 0
```

If Windows blocks local scripts, the VS Code tasks already use a process-only
bypass. For manual commands, use:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\build.ps1
```

## Helpful diagnostics

### “Microsoft's x64 C++ build tools were not found”

Open **Visual Studio Installer**, click **Modify**, enable **Desktop development
with C++**, and install. VS Code itself is an editor; it does not include MSVC.

### “OpenCVConfig.cmake was not found”

Search your OpenCV folder for `OpenCVConfig.cmake`, then pass its parent folder
to the configure task. For the official Windows package, that parent is normally
`C:\opencv\build`—not `x64\vc16\bin`.

### Missing `opencv_*.dll`

Rebuild after a successful configure. CMake copies the detected OpenCV runtime
folder beside `BionicArm.exe`. If you use a custom OpenCV layout, copy its DLLs
to `build\Debug` or add its `bin` folder to `PATH`.

### Camera does not open

- Close the Windows Camera app, Teams, Discord, browsers, and other camera users.
- Enable camera access in **Settings > Privacy & security > Camera**.
- Change the debugger's argument in `.vscode/launch.json` from `0` to `1`, or run
  `.\scripts\run.ps1 -Camera 1`.

## Where to add hand tracking

Keep the camera loop in `main.cpp`. Add a class that implements `IHandTracker`:

```cpp
class MyHandTracker final : public IHandTracker {
public:
    std::vector<HandObservation> detect(const cv::Mat& bgrFrame) override {
        // Preprocess frame, run the model, and return normalized landmarks.
        return {};
    }

    std::string name() const override { return "My hand tracker"; }
};
```

Then replace:

```cpp
std::make_unique<NullHandTracker>()
```

with your tracker. Keep hardware/servo control separate from vision at first:
convert landmarks into five normalized finger bend values, validate them on
screen, then send bounded commands to the arm controller.
