# Nuro Omega v12 — For Chess for Android (by Aart Bik)

## Two Ways to Load into Chess for Android (by Aart Bik)
The GitHub Actions workflow builds **both** formats in one bundle (`NuroOmegaV12-ChessForAndroid-Bundle`):

### Method 1: OEX `.apk` Install (`NuroOmegaV12-OEX.apk`)
1. Install `NuroOmegaV12-OEX.apk` on your Android phone.
2. Open **Chess for Android** (by Aart Bik).
3. **Long-press** anywhere on the chessboard -> select **UCI and XBoard** -> **Import Engine**.
4. Choose **Nuro Omega v12 (Original)** from the list!

### Method 2: Direct ARM64 Binary Import (`nuro_omega_v12-arm64`) — No APK Install Needed
1. Copy `nuro_omega_v12-arm64` to your phone's `Download` folder.
2. Open **Chess for Android** (by Aart Bik).
3. **Long-press** the chessboard -> **UCI and XBoard** -> **Install Engine from SD** (or **Import Engine** -> file picker) -> select `nuro_omega_v12-arm64`.
