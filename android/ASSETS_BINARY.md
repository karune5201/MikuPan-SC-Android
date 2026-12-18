# 游戏数据来源：assets/binary 或共享目录

安卓版 MikuPan 运行期按以下优先级查找游戏数据（见
`src/mikupan/io/mikupan_file.cpp` 的 `MikuPan_AndroidAssetsDataFolder()`）：

1. **APK 内部** `assets/binary/`（也接受 `assets/` 或 `assets/game/`）
   —— 需要同时存在 `IMG_HD.BIN` 和 `IMG_BD.BIN`（Xbox 版数据）。
2. 回退到共享存储：`/storage/emulated/0/Android/media/<包名>/`（以及
   `Android/data/<包名>/files`）。

即「安装包里有数据就用安装包里的，没有就用共享目录里的」，两种方式可同时存在，
内部数据优先。

## 方式 A：打包进 APK（自带游戏文件）

构建时把游戏数据放进 `android/assets_binary/`（该目录不入库，见 `.gitignore`），
或传入 `-DMIKUPAN_ANDROID_GAME_DIR=/path/to/data`：

```bash
mkdir -p android/assets_binary
cp IMG_HD.BIN IMG_BD.BIN android/assets_binary/
cmake --build build-android --target MikuPan-apk
```

打包脚本会把该目录以 **stored（未压缩）** 方式写入 APK 的 `assets/binary/`，
运行期即可用 `AAsset_openFileDescriptor` 按字节区间映射。

> 注意：`IMG_HD.BIN` 很大（数 GB），**不要**提交进 git；只在本地/CI 构建时临时放置，
> 或在已打包好的无游戏 APK 上用下面的注入脚本事后追加。

## 方式 B：无游戏 APK + 事后注入

CI 产出的 `MikuPan.apk` 不含游戏数据。下载后用脚本把数据追加进去：

```bash
export PATH="$ANDROID_HOME/build-tools/35.0.0:$PATH"   # 提供 zipalign / apksigner
tools/inject_assets_binary.sh MikuPan.apk ./game_data ./mikupan-debug.keystore MikuPan-game.apk
```

脚本以 `7z -mx=0` 追加 `assets/binary/`（保持未压缩），再 `zipalign`、用统一签名
`mikupan-debug.keystore`（密码 android，别名 androiddebugkey）签名，可覆盖安装。

## 方式 C：只放共享目录（APK 不带数据）

把 `IMG_HD.BIN`、`IMG_BD.BIN` 放到：

```
/storage/emulated/0/Android/media/<应用包名>/
```

直接安装无游戏的 APK 即可读取该目录。
