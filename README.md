# SirBranteTrainer (SecBrain Trainer Framework)

![Sir Brante Trainer](https://img.shields.io/badge/Status-Active-success.svg)
![Platform](https://img.shields.io/badge/Platform-Windows-blue.svg)
![Language](https://img.shields.io/badge/Language-C%23_WPF_|_C%2B%2B-purple.svg)

**SirBranteTrainer** is a trainer framework developed for the game *The Life and Suffering of Sir Brante*. This project combines a modern user interface (WPF) with system-level memory manipulation (Internal DLL Injection) utilizing Named Pipes for communication.

⚠️ **DISCLAIMER:** 
> This project is created **STRICTLY FOR EDUCATIONAL AND RESEARCH PURPOSES ONLY**. 
> The primary goal is to study memory architecture, basic Reverse Engineering techniques, and Inter-Process Communication (IPC) between C# and C++. 
> Please do not use this project for commercial purposes or to ruin the gaming experience of others. Please support the developers by purchasing the game!

---

## 🏗️ Architecture

The project is divided into 2 core components that operate independently and communicate via **Named Pipes**:

1. **LauncherUI (C# - WPF / MVVM):** 
   - A modern User Interface featuring a Dark Theme and Masonry Layout.
   - Responsible for locating the game process and injecting the C++ library (DLL) into it.
   - Sends/Receives real-time data to/from the Game via a Named Pipe Server.

2. **CoreDLL (C++ - Internal DLL):**
   - A C++ library injected directly into the game's memory space.
   - Utilizes **MinHook** to intercept (hook) internal Engine functions (Unity/Mono).
   - Directly reads/writes memory and responds to the C# UI via a Named Pipe Client.

---

## 🚀 Usage Instructions

### 1. Building the Project

To compile the project from source, you will need:
- **Visual Studio 2022** (Requires workloads: `.NET Desktop Development` and `Desktop development with C++`).

**Build Steps:**
1. Open the `SirBranteTrainer.sln` file in Visual Studio.
2. Change the Build configuration on the toolbar to **`Release`** and **`x64`**.
3. Press `Ctrl + Shift + B` (Build Solution) or right-click the Solution -> **Build**.
4. The final artifacts (a lightweight `.exe` and the `.dll` library) will be generated in the `Release_Trainer` directory.

### 2. Running the Trainer

1. Launch *The Life and Suffering of Sir Brante* and wait until you reach the Main Menu or are in-game.
2. Run the `SirBranteTrainer.exe` file (If injection fails, try **Run as Administrator**).
3. Click the **CONNECT TO GAME** button on the trainer's interface.
4. Once the status indicator turns green (**CONNECTED**), you can start using the features.

### 3. Note on "Relations" Features
- Relationship stats are only loaded into memory by the game during decision-making events.
- **How to use:** Toggle the "Lock" on the trainer for the desired value, then click on the character's portrait in-game (or wait for a decision scene). The trainer will trick the game into reading your spoofed value.

---

## 🛠️ Technologies Used
- **.NET 8 WPF**: Modern UI Framework.
- **MinHook**: X86/X64 API Hooking Library.
- **C++17**: System-level Memory Manipulation.
- **NamedPipe**: High-performance Inter-Process Communication (IPC).


