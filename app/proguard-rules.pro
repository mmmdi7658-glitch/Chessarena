# JNI uses these method names as stable native entry points.
-keep class com.chessarena.engine.NativeBridge { *; }
# Room entities/DAOs are accessed reflectively by generated adapters.
-keep class com.chessarena.data.** { *; }
