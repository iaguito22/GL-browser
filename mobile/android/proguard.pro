# Entry points named in AndroidManifest.xml
-keep class dev.gl.browser.GLApp { <init>(); }
-keep class dev.gl.browser.MainActivity { <init>(); }
# Names the JNI library links against
-keepclasseswithmembernames class * { native <methods>; }
# Readable crash reports
-dontobfuscate
-keepattributes SourceFile,LineNumberTable
