package com.fennectools.core.designsystem

import androidx.compose.ui.graphics.Color
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNotEquals
import org.junit.Assert.assertTrue
import org.junit.Test

/**
 * 0.34.0 画布深浅色板选择：纯 JVM 断言（不依赖 Compose runtime），防止浅色画布
 * 漏接某个组件色组或深色基线被意外改写。
 */
class MiCanvasPaletteTest {

    @Test
    fun of_selectsPaletteByDarkFlag() {
        assertTrue(MiCanvasColors.of(true).dark)
        assertFalse(MiCanvasColors.of(false).dark)
    }

    @Test
    fun darkPalette_keepsLegacyCoreTokens() {
        val dark = MiCanvasColors.of(true)
        assertEquals(MiTokens.CanvasBg, dark.bg)
        assertEquals(MiTokens.CanvasCard, dark.card)
        assertEquals(MiTokens.CanvasText, dark.text)
        assertEquals(MiTokens.CanvasGlassStrong, dark.glassStrong)
        assertEquals(MiTokens.CanvasMetalHi, dark.knob.metalHi)
        assertEquals(MiTokens.CanvasWheelMid, dark.wheel.bodyMid)
        assertEquals(Color.Transparent, dark.touchpad.border)
    }

    @Test
    fun lightPalette_usesLightCanvasTokens() {
        val light = MiCanvasColors.of(false)
        assertEquals(MiTokens.CanvasBgLight, light.bg)
        assertEquals(MiTokens.CanvasCardLight, light.card)
        assertEquals(MiTokens.CanvasTextLight, light.text)
        assertEquals(MiTokens.CanvasGlassStrongLight, light.glassStrong)
        assertEquals(MiTokens.CanvasKnobMetalHiLight, light.knob.metalHi)
        assertEquals(MiTokens.CanvasWheelMidLight, light.wheel.bodyMid)
        assertEquals(MiTokens.CanvasTouchpadBodyLight, light.touchpad.body)
        assertNotEquals(Color.Transparent, light.touchpad.border)
    }

    @Test
    fun lightAndDark_differAcrossEveryComponentGroup() {
        val dark = MiCanvasColors.of(true)
        val light = MiCanvasColors.of(false)
        assertNotEquals(dark.bg, light.bg)
        assertNotEquals(dark.chrome.fillTop, light.chrome.fillTop)
        assertNotEquals(dark.knob.ring, light.knob.ring)
        assertNotEquals(dark.wheel.tick, light.wheel.tick)
        assertNotEquals(dark.joystick.arrow, light.joystick.arrow)
        assertNotEquals(dark.touchpad.dot, light.touchpad.dot)
    }

    @Test
    fun lightPalette_coreSurfacesAreOpaqueAndReadable() {
        val light = MiCanvasColors.of(false)
        assertEquals(1f, light.bg.alpha)
        assertEquals(1f, light.card.alpha)
        // 浅色主文字必须明显深于画布底：用亮度近似断言（防止误用白字）
        assertTrue(light.text.luminance() < light.bg.luminance())
        assertTrue(light.textDim.luminance() < light.bg.luminance())
    }

    private fun Color.luminance(): Float =
        0.299f * red + 0.587f * green + 0.114f * blue
}