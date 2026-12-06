// Vetra CarPlay engine: a Linux host for DiPlay's CarPlay protocol core.
// The DiPlay sources (git submodule `diplay`, GPL-3.0, github.com/shihabal3amri/DiPlay) are compiled
// directly into this JVM module; only their platform-neutral protocol packages are used, and the few
// Android APIs they touch are replaced by the small shims in src/main/kotlin/android.
plugins {
    kotlin("jvm") version "2.2.10"
    application
}

repositories { mavenCentral() }

val diplay = "diplay/shared/src/main/java"

sourceSets {
    main {
        kotlin {
            srcDir("src/main/kotlin")
            srcDir(diplay)
            // Protocol packages only. Everything Android-specific (UI, hotspots, USB, HUD, telephony) stays out.
            include("hu/**", "android/**")
            include("com/shilapi/xcertplay/airplay/**")
            include("com/shilapi/xcertplay/iap2/**")
            include("com/shilapi/xcertplay/mfi/**")
            include("org/concentus/**")
            val x = "com/shilapi/xcertplay"
            include("$x/compat/Base64Compat.kt")
            include("$x/media/TouchLatencyProbe.kt")
            include("$x/network/AirPlayPortSelector.kt", "$x/**/Vetra*.kt")
            include("$x/transport/BlockingDuplexByteStream.kt", "$x/transport/I2cTransport.kt",
                    "$x/transport/Iap2CsmChannel.kt", "$x/transport/Iap2FileTransferReceiver.kt",
                    "$x/transport/Iap2WirelessControlClient.kt", "$x/transport/Iap2IdentificationClient.kt",
                    "$x/transport/Iap2ControlDeadline.kt", "$x/transport/Iap2LinkEngine.kt",
                    "$x/transport/Iap2LinkChannel.kt", "$x/transport/Iap2RxLog.kt",
                    "$x/transport/Iap2VehicleStatus.kt", "$x/transport/Iap2LocationClient.kt",
                    "$x/transport/Iap2WiredControlClient.kt")
        }
    }
}

dependencies {
    implementation("org.bouncycastle:bcprov-jdk18on:1.79")
    testImplementation(kotlin("test"))
}

tasks.test { useJUnitPlatform() }

kotlin { jvmToolchain(21) }

application {
    mainClass.set("hu.vetra.carplay.MainKt")
    applicationName = "vetra-carplay"
    applicationDefaultJvmArgs = listOf("-XX:+UseSerialGC", "-Xss512k", "-Xmx256m")
}
