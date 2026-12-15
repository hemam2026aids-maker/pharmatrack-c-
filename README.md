# PharmaTrack - Pharmaceutical Batch Tracking System

A beginner-friendly C++ backend + HTML/CSS/JavaScript frontend project.

## Technology
- C++17 backend
- cpp-httplib for HTTP API
- SQLite for persistent storage
- nlohmann/json for JSON
- HTML, CSS and JavaScript frontend

## Requirements (Windows)
1. Install VS Code.
2. Install the **C/C++** and **CMake Tools** extensions in VS Code.
3. Install Visual Studio Build Tools (Desktop development with C++) or another C++17 compiler.
4. Install CMake.
5. Install Git.
6. Install vcpkg and the libraries:

```powershell
git clone https://github.com/microsoft/vcpkg.git C:\vcpkg
C:\vcpkg\bootstrap-vcpkg.bat
C:\vcpkg\vcpkg.exe install cpp-httplib nlohmann-json sqlite3
```

## Build the C++ backend
Open the `PharmaTrack` folder in VS Code. Open Terminal > New Terminal and run:

```powershell
cmake -S backend -B backend/build -DCMAKE_TOOLCHAIN_FILE=C:/vcpkg/scripts/buildsystems/vcpkg.cmake
cmake --build backend/build --config Release
```

Run the backend:

```powershell
.\backend\build\Release\pharmatrack.exe
```

If your build creates the executable directly under `backend/build`, run:
`.\backend\build\pharmatrack.exe`

You should see: `PharmaTrack C++ backend running at http://localhost:8080`

Keep this terminal running.

## Run the webpage
1. In VS Code, install the **Live Server** extension.
2. Right-click `frontend/index.html`.
3. Select **Open with Live Server**.
4. The webpage should open at a localhost address, usually port 5500.

The frontend calls the C++ backend at `http://localhost:8080`.

## Important
- Do not open `index.html` by double-clicking it; use Live Server.
- Start the C++ backend before using the webpage.
- The SQLite database `pharmatrack.db` is created automatically in the backend's working directory.
- This is an academic demonstration project, not a validated pharmaceutical or medical system. Use sample data only.
