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
            include("hu/**", "android/**", "androidx/**")
            include("com/shilapi/xcertplay/airplay/**")
            include("com/shilapi/xcertplay/iap2/**")
            include("com/shilapi/xcertplay/mfi/**")
            include("org/concentus/**")
        }
    }
}

dependencies {
    implementation("org.bouncycastle:bcprov-jdk18on:1.79")
    implementation("org.jmdns:jmdns:3.6.3")
}

kotlin { jvmToolchain(21) }

application {
    mainClass.set("hu.vetra.carplay.MainKt")
    applicationName = "vetra-carplay"
    applicationDefaultJvmArgs = listOf("-XX:+UseSerialGC", "-Xss512k", "-Xmx256m")
}
