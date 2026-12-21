package com.fennectools.core.designsystem

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

/**
 * 0.32.0 P6 外观模式纯逻辑：settings.json 键解析与「手动优先，System 才跟随系统」。
 */
class MiThemeModeTest {

    @Test
    fun fromKey_mapsKnownKeys() {
        assertEquals(MiThemeMode.System, MiThemeMode.fromKey("system"))
        assertEquals(MiThemeMode.Light, MiThemeMode.fromKey("light"))
        assertEquals(MiThemeMode.Dark, MiThemeMode.fromKey("dark"))
    }

    @Test
    fun fromKey_acceptsCaseAndWhitespace() {
        assertEquals(MiThemeMode.Dark, MiThemeMode.fromKey(" DARK "))
        assertEquals(MiThemeMode.Light, MiThemeMode.fromKey("Light"))
    }

    @Test
    fun fromKey_fallsBackToSystemForMissingOrUnknown() {
        assertEquals(MiThemeMode.System, MiThemeMode.fromKey(null))
        assertEquals(MiThemeMode.System, MiThemeMode.fromKey(""))
        assertEquals(MiThemeMode.System, MiThemeMode.fromKey("auto"))
        assertEquals(MiThemeMode.System, MiThemeMode.fromKey("true"))
    }

    @Test
    fun key_roundTripsThroughFromKey() {
        MiThemeMode.entries.forEach { mode ->
            assertEquals(mode, MiThemeMode.fromKey(mode.key))
        }
    }

    @Test
    fun resolveDark_manualOverridesSystem() {
        assertFalse(MiThemeMode.Light.resolveDark(systemDark = true))
        assertTrue(MiThemeMode.Dark.resolveDark(systemDark = false))
    }

    @Test
    fun resolveDark_systemFollowsSystem() {
        assertTrue(MiThemeMode.System.resolveDark(systemDark = true))
        assertFalse(MiThemeMode.System.resolveDark(systemDark = false))
    }
}