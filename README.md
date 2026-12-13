# SmartSpend

SmartSpend is a personal finance tracker built in C11 for Windows. It includes a native Win32 desktop interface and a command-line mode. The application stores transactions and budgets locally with Windows DPAPI encryption, and can export transaction data and reports.

## Interface

<p align="center">
  <img src="assets/banner.png" alt="SmartSpend banner" width="100%" />
</p>

<p align="center">
  <img src="assets/dashboard_preview.png" alt="SmartSpend dashboard" width="100%" />
</p>

The desktop interface includes:
- A dashboard with monthly totals, spending trends, and recent transactions.
- A transaction list with options to add and delete entries.
- Category budgets with progress indicators.
- Spending charts and a monthly forecast.
- A what-if calculator for estimating potential savings.
- CSV and text report exports.

## Features

<p align="center">
  <img src="assets/features_preview.png" alt="Budget tracker and what-if simulator" width="100%" />
</p>

| Feature | Description |
|---|---|
| Dashboard | Shows spending totals, monthly trends, and recent transactions. |
| Transactions | Add, categorize, view, and delete expenses. |
| Budgets | Set a spending limit for each category and view the amount used. |
| Forecast | Uses recent monthly spending data to estimate the next month's total. |
| What-if calculator | Estimates yearly savings when spending in a category is reduced. |
| Recurring expenses | Adds recurring transactions for a new month while avoiding duplicates. |
| Data storage | Encrypts local transaction and budget files using Windows DPAPI. |
| Exports | Exports transactions to CSV and generates a text report. |

## Team

SmartSpend was developed by **The Shield** as a university software development project.

<p align="center">
  <img src="assets/team_contributions.png" alt="Team contributions" width="100%" />
</p>

| Team member | Responsibilities |
|---|---|
| **Sabiar Hossain Liku** | Main application flow, Win32 interface, shared data structures, storage, forecasting, recurring transactions, and category handling. |
| **Siam Sarkar** | Transaction list operations, dynamic memory allocation, and chart rendering. |
| **Faida Jahan Tisha** | Budget calculations, budget status checks, CSV export, and text reports. |

## Requirements

- Windows 10 or Windows 11
- GCC with C11 support, such as MinGW-w64 or MSYS2
- GNU Make

The project uses the Windows API for its desktop interface and does not require third-party runtime libraries.

## Build and run

Build the desktop application and command-line version:

```bash
make
```

Run the desktop application:

```powershell
.\smartspend.exe
```

Run the command-line version:

```powershell
.\smartspend_cli.exe
```

Run the test suite:

```bash
make test
```

Generate sample transactions:

```bash
make sample
```

Remove build outputs:

```bash
make clean
```

## Tests

The test suite is in `tests/test_main.c`. It covers:
- Date formatting and month comparisons.
- Transaction insertion, lookup, deletion, and list management.
- Category creation and lookup.
- Spending calculations, forecasts, and recurring transactions.
- Budget limits and budget status.
- CSV and text report exports.

Run the tests with `make test`.

## Project structure

```text
SmartSpend/
├── assets/          # Images used in the README
├── data/            # Local transaction and budget files
├── exports/         # Generated CSV and text reports
├── src/
│   ├── budget.c/.h
│   ├── category.c/.h
│   ├── chart.c/.h
│   ├── cli.c/.h
│   ├── common.c/.h
│   ├── export.c/.h
│   ├── gui.c/.h
│   ├── insights.c/.h
│   ├── main.c
│   ├── storage.c/.h
│   └── transaction.c/.h
├── tests/
│   └── test_main.c
├── .gitignore
└── Makefile
```

## Code style

The project uses C11, four-space indentation, and compiler warnings through `-Wall -Wextra`. Core functionality is split into separate modules for transactions, budgets, categories, storage, exports, and spending insights.


## Data security

SmartSpend encrypts local transaction and budget files at rest using the Windows Data Protection API (DPAPI). Windows protects the data using the current Windows user profile. The app decrypts the records when loading and encrypts them again when saving. Existing plaintext transaction and budget files are upgraded when successfully loaded.

CSV and text exports remain readable and are not encrypted. Keep exported files private and delete copies when no longer needed. DPAPI does not protect against someone using the same unlocked Windows account, malware running as that user, or a compromised device. This is a local student project, not an audited banking system. Do not store bank passwords or card PINs. See [SECURITY.md](SECURITY.md) for details and a demonstration guide.
