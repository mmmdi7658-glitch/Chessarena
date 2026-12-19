راهنمای ساخت APK
پیش‌نیازها
JDK 17
Gradle 9.9.3
Android Gradle Plugin 9.6.0
Android SDK Platform 37 و Build Tools 37.0.0
NDK 28.2.13676358
CMake 3.31.6
ABI مورد نیاز این نسخه: arm64-v8a
Build در محیط Android Studio
فولدر اصلی ChessArena را باز کن.
اجازه بده Gradle Sync انجام شود.
SDK Platform 37، Build Tools 37.0.0، NDK 28.2.13676358 و CMake 3.31.6 را نصب کن.
از منوی Build گزینه Build APK(s) را اجرا کن.
فایل دیباگ در app/build/outputs/apk/debug/app-debug.apk قرار می‌گیرد.
Build خط فرمان
./scripts/build-debug.sh
Build روی گوشی
IDE موبایل باید همه این موارد را پشتیبانی کند: Kotlin 2.x، Jetpack Compose، Gradle، Android SDK، CMake و NDK برای arm64. پشتیبانی Kotlin به‌تنهایی کافی نیست. در صورت نبود NDK/CMake، کتابخانه libchessarena.so ساخته نمی‌شود و APK کامل نخواهد بود.

آزمون هسته مستقل
./scripts/test-native.sh
این آزمون به Android SDK نیاز ندارد.
