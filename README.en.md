# ComputerCard

[简体中文](README.md) · English

ComputerCard is a portable Windows x64 tool for PC inventories and repair handoffs. Select **读取本机** to fill a card with the CPU, motherboard, memory, graphics, storage, and network adapters in the current PC. You can also enter a card by hand and keep its purpose, fault symptoms, or upgrade history alongside the specifications.

- **Take the inventory with you.** The portable ZIP is under 1 MB (990,975 bytes). Extract it and run the app. On first launch with an empty inventory, the files in the portable folder totaled about 1.38 MB, including the database and log. Close the app and copy the folder to a USB drive to take both the program and its records with you.
- **Hand over just what’s needed.** If a colleague asks which memory module is installed, copy the memory row. For a full parts list, copy the configuration from the card preview. To share a group of machines, export the current search results to CSV or JSON.

[Download the Windows x64 portable edition · Version 1.5.2 · Build 8 (0008)](https://github.com/IoTcancan/ComputerCard/releases/tag/v1.5.2)

## Getting started

Extract the portable ZIP to a writable folder and run `ComputerCard.exe`. On first launch, the app creates `data/computers.db` alongside the executable. It uses native Win32 controls and system fonts, with SQLite compiled into the executable. Before moving or upgrading the app, close it and copy the entire `data/` folder.

- **Find and edit a card.** Press `Ctrl+F` to search. Select a card on the left to see its configuration on the right. Double-click a name or field to edit it.
- **Preview and copy.** Choose **预览名片** to see a large view of the configuration and notes, or copy the configuration as text. **预览名片 2** opens a dark cover layout with an editable year.
- **Exchange and back up data.** Use **数据管理** to import or export CSV and JSON, or to back up and restore the database. Exports include the current search results. Clear the search to export all cards. Imports back up the database before appending records.

## Screenshots

![Main window with a selected PC, its hardware details, and notes](screenshots/card-details.png)

<details>
<summary>View the empty library, new card form, and both previews</summary>

![Empty library on first launch, with the Add button available](screenshots/empty-library.png)

![New card form with hardware fields and a button to collect this PC’s details](screenshots/new-card.png)

![Standard card preview with grouped hardware and notes](screenshots/card-preview.png)

![Dark cover preview with hardware specifications and an editable year](screenshots/cover-preview.png)

</details>

## Build from source

On Windows, install the Visual Studio **Desktop development with C++** workload, a Windows SDK, and PowerShell 7. From the repository root, run:

```powershell
pwsh -File .\build.ps1
```

The script locates the x64 MSVC toolchain. You can also run the same command from an x64 Native Tools environment. The executable is written to `dist/ComputerCard.exe` and build logs to `build/logs/`.

[User guide and Minisign commands (Chinese)](packaging/Support/readme.txt) · [Version history (Chinese)](packaging/Support/History.txt) · [Third-party notices](THIRD-PARTY-NOTICES.txt)
