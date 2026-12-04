import java.io.File
import java.util.Properties

plugins {
    id("com.android.application")
    id("org.jetbrains.kotlin.android")
}

// one version for the APK, the engine and the desktop builds
val appVersionCode = 20
val appVersionName = File(rootDir, "../VERSION").readText().trim()

// release signing: dist/config/signing.properties (git-ignored, like all of dist/)
//   storeFile=C:/path/to/blobby3-release.jks
//   storePassword=...   keyAlias=blobby   keyPassword=...
// without it, the old keystore/blobby-release.jks; BLOBBY_KEY_PASS overrides the passwords.
// No password is ever written here: without one the release APK stays unsigned.
val signingProps = Properties().apply {
    val f = File(rootDir, "../dist/config/signing.properties")
    if (f.exists()) f.inputStream().use { load(it) }
}
val keystore = signingProps.getProperty("storeFile")?.let { File(it) }
    ?: File(rootDir, "../keystore/blobby-release.jks")
// a signing secret: BLOBBY_KEY_PASS first, then the properties file (null if neither)
fun signingSecret(name: String): String? =
    System.getenv("BLOBBY_KEY_PASS") ?: signingProps.getProperty(name)

android {
    namespace = "it.sixpain.blobby3"
    compileSdk = 35
    ndkVersion = "28.2.13676358"

    defaultConfig {
        applicationId = "it.sixpain.blobby3"
        minSdk = 21
        targetSdk = 34
        versionCode = appVersionCode
        versionName = appVersionName

        ndk {
            abiFilters += listOf("arm64-v8a", "armeabi-v7a", "x86_64")
        }
        externalNativeBuild {
            cmake {
                arguments += listOf(
                    "-DANDROID_STL=c++_static",
                    "-DBLOBBY3_VERSION_NAME=$appVersionName",
                    "-DCMAKE_SHARED_LINKER_FLAGS=-Wl,-z,max-page-size=16384",
                )
                targets += listOf("blobby", "SDL2")
            }
        }
    }

    signingConfigs {
        if (keystore.exists() && signingSecret("storePassword") != null) {
            create("release") {
                storeFile = keystore
                storePassword = signingSecret("storePassword")
                keyAlias = signingProps.getProperty("keyAlias", "blobby")
                keyPassword = signingSecret("keyPassword") ?: signingSecret("storePassword")
            }
        }
    }

    buildTypes {
        release {
            isMinifyEnabled = false
            signingConfig = signingConfigs.findByName("release")
            externalNativeBuild {
                cmake {
                    arguments += "-DBLOBBY_CHEATS=OFF"
                }
            }
        }
        // the TEST app: next to the real one, with the test cheats
        debug {
            applicationIdSuffix = ".test"
            externalNativeBuild {
                cmake {
                    arguments += listOf("-DBLOBBY_CHEATS=ON", "-DCMAKE_BUILD_TYPE=RelWithDebInfo")
                }
            }
        }
    }

    externalNativeBuild {
        cmake {
            path = file("../../engine/CMakeLists.txt")
            version = "3.22.1"
        }
    }

    sourceSets {
        getByName("main") {
            // SDL's Java side, from the same SDL 2.28.3 tree as libSDL2.so
            java.srcDirs("../../engine/third_party/SDL2-src/android-project/app/src/main/java")
            assets.srcDirs("../../assets")
        }
    }

    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }
}

kotlin {
    jvmToolchain(17)
}
