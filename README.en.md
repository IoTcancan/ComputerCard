# ComputerCard

[简体中文](README.md) · English

ComputerCard keeps a local PC inventory on Windows x64 for equipment audits, repair records, and handoffs. Each PC has a card. Hardware details can be collected from the current machine or entered by hand. You can copy one component’s specifications or export the current search results to CSV or JSON.

The Build 0008 portable ZIP is about **0.99 MB** (990,975 bytes, or about 0.95 MiB). The extracted files total about **1.36 MB**. On first launch with an empty inventory, the files in the portable folder totaled about **1.38 MB**, including the database and runtime log. The folder grows as you add cards and retain backups.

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

## Implementation

- **Desktop UI.** The main application uses C and a Win32 message loop. Edit fields, the toolbar, and lists use Windows controls. The inventory list supplies display data on demand through `LVS_OWNERDATA`. A C++ module draws elements such as icons with the system Direct2D library. See the [main window](src/app.c) and [drawing code](src/ui_paint.cpp).
- **Hardware collection.** CPUID supplies processor identification and SMBIOS supplies firmware-reported hardware details. Display and network adapter names come from Windows Plug and Play device properties. Disk details are queried through storage device interfaces. Field coverage depends on what the firmware and drivers expose. See the [collector](src/hardware.c), [SMBIOS parser](src/hardware_smbios.c), and [device enumeration](src/hardware_devices.c).
- **Storage.** SQLite is compiled into the executable. A database worker processes queries, saves, imports, and exports in sequence and notifies the UI through window messages. Card saves use transactions. Imports start with a database backup. A large import delays database tasks queued behind it. See the [worker queue](src/worker.c) and [storage implementation](src/store.c).

**Search behavior at scale.** Search applies substring matching across names, hardware fields, and notes, then loads every field of every matching card into memory. The virtual list reduces the row data held by the control, but the result set still grows with the number of matches. Search latency and process memory are separate considerations when assessing a large inventory.

## Build from source

On Windows, install the Visual Studio **Desktop development with C++** workload, a Windows SDK, and PowerShell 7. From the repository root, run:

```powershell
pwsh -File .\build.ps1
```

The script locates the x64 MSVC toolchain. You can also run the same command from an x64 Native Tools environment. The executable is written to `dist/ComputerCard.exe` and build logs to `build/logs/`.

[User guide and Minisign commands (Chinese)](packaging/Support/readme.txt) · [Version history (Chinese)](packaging/Support/History.txt) · [Third-party notices](THIRD-PARTY-NOTICES.txt)
