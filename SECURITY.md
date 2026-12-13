# SmartSpend security notes

## Protection added
SmartSpend uses the Windows Data Protection API (DPAPI) to encrypt local transaction and budget files at rest.

- `CryptProtectData` encrypts serialized records before they are written.
- `CryptUnprotectData` decrypts them when the application loads.
- Encryption is tied to the current Windows user profile.
- Encrypted files begin with the `SSDP1` marker.
- Writes use a temporary file followed by a replace operation.
- Older plaintext transaction and budget files are read for compatibility and rewritten in encrypted form after successful loading.

## Scope and limitations
Protected files: `data/transactions.dat` and `data/budgets.dat`.

CSV and text reports in `exports/` remain readable by design. Data is also present in application memory while the program is running. Anyone with access to the same unlocked Windows account may be able to use the application or access exports. Malware running as that account may also access data. DPAPI files may not be decryptable under a different Windows account or after moving to another computer.

This is a local student project, not an audited banking application. Do not store bank passwords, card PINs, or authentication secrets in SmartSpend.

## Demonstration for project review
1. Add a test transaction using fake information and close SmartSpend.
2. Open `data/transactions.dat` in a text editor. It should not show readable transaction details and starts with `SSDP1`.
3. Reopen SmartSpend under the same Windows account and confirm the transaction loads.
4. Explain that Windows DPAPI protects the stored file using the current account profile.
