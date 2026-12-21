package com.fennectools.app

import com.fennectools.core.sync.*

import com.fennectools.core.audio.*

import com.fennectools.core.chat.*

import com.fennectools.core.clipboard.*

import com.fennectools.core.workspace.*

import android.content.Context
import android.content.ContextWrapper
import androidx.test.core.app.ApplicationProvider
import androidx.test.ext.junit.runners.AndroidJUnit4
import com.fennectools.core.designsystem.MiThemeMode
import com.fennectools.feature.touchpad.TouchpadConfig
import com.fennectools.core.workspace.CustomMouseKeys
import com.fennectools.core.protocol.CustomHotkey
import com.fennectools.core.protocol.HotkeyStep
import com.fennectools.core.protocol.MAX_CUSTOM_HOTKEYS
import org.json.JSONArray
import org.json.JSONObject
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith
import java.io.File
import java.util.Base64
import java.util.UUID

/**
 * S4/S0：设置持久化与迁移回归（v4 单页/多页、加性字段、畸形钳制、LAN 配对）。
 *
 * 用 [ContextWrapper] 覆盖 filesDir 指向临时目录，避免触碰真机上的用户 settings.json；
 * 落盘在单线程执行器，测试用 [awaitFile] 轮询目标状态而不是 sleep 固定时长。
 */
@RunWith(AndroidJUnit4::class)
class SettingsStoreTest {

    private val appContext: Context = ApplicationProvider.getApplicationContext()

    private fun newDir(): File {
        val dir = File(appContext.cacheDir, "settings-test-${UUID.randomUUID()}").apply { mkdirs() }
        return dir
    }

    private fun newStore(dir: File): SettingsStore {
        val context = object : ContextWrapper(appContext) {
            override fun getFilesDir(): File = dir
        }
        return SettingsStore(context)
    }

    private fun settingsFile(dir: File) = File(dir, "settings.json")

    private fun awaitFile(
        file: File,
        timeoutMs: Long = 4_000,
        predicate: (JSONObject) -> Boolean,
    ): JSONObject {
        val deadline = System.currentTimeMillis() + timeoutMs
        var last: String? = null
        while (System.currentTimeMillis() < deadline) {
            if (file.exists()) {
                last = file.readText()
                val parsed = runCatching { JSONObject(last) }.getOrNull()
                if (parsed != null && predicate(parsed)) return parsed
            }
            Thread.sleep(20)
        }
        throw AssertionError("等待 settings.json 落盘超时；最后内容=$last")
    }

    private fun hexId(n: Int): String = "%032x".format(n)

    private fun validToken(): String = Base64.getEncoder().encodeToString(ByteArray(32) { 7 })

    @Test
    fun missingFile_bootstrapsDefaultsAndStableDeviceId() {
        val dir = newDir()
        val store = newStore(dir)

        assertEquals(TouchpadConfig(), store.config)
        assertEquals(MiThemeMode.System, store.themeMode)
        assertTrue(store.soundEnabled)
        assertTrue(store.vibrationEnabled)
        assertTrue(store.clipboardEnabled)
        assertTrue(store.lanClientEnabled)
        assertTrue(store.schemeLibrary.schemes.isNotEmpty())
        assertTrue(store.lanDeviceId.matches(Regex("[0-9a-f]{32}")))

        val persisted = awaitFile(settingsFile(dir)) { json ->
            json.optInt("version", 0) == 4 && json.optString("lanDeviceId") == store.lanDeviceId
        }
        assertEquals(store.lanDeviceId, persisted.optString("lanDeviceId"))

        // 重新加载：设备 id 稳定（不因每次启动重新生成而破坏 PC 侧配对）
        val reloaded = newStore(dir)
        assertEquals(store.lanDeviceId, reloaded.lanDeviceId)
    }

    @Test
    fun legacyVersion_resetsToDefaultsAndRewritesCurrentVersion() {
        val dir = newDir()
        val legacy = JSONObject().apply {
            put("version", 3)
            put("touchpad", JSONObject().apply { put("sensitivity", 2.9) })
            put("soundEnabled", false)
            put(
                "customHotkeys",
                JSONArray().put(
                    JSONObject().apply {
                        put("id", 1L)
                        put("label", "旧键")
                        put("steps", JSONArray().put(JSONObject().apply {
                            put("mods", 2)
                            put("vk", 65)
                        }))
                    }
                ),
            )
        }
        settingsFile(dir).writeText(legacy.toString())

        val store = newStore(dir)
        assertEquals(TouchpadConfig(), store.config)
        assertTrue(store.soundEnabled)
        assertTrue(store.customHotkeys.isEmpty())

        // 版本不符触发重置；设备 id 生成后落盘覆盖为 v4
        val rewritten = awaitFile(settingsFile(dir)) { it.optInt("version", 0) == 4 }
        assertEquals(TouchpadConfig().sensitivity.toDouble(), rewritten.optJSONObject("touchpad")?.optDouble("sensitivity"))
    }

    @Test
    fun v4_roundTrip_preservesValuesHotkeysAndLanPair() {
        val dir = newDir()
        val store = newStore(dir)
        val token = ByteArray(32) { it.toByte() }
        store.update(sensitivity = 2.2f, naturalScroll = true, scrollThreshold = 40f)
        store.updateSoundVolume(0.35f)
        store.updateVibrationIntensity(0.6f)
        store.updateThemeMode(MiThemeMode.Dark)
        store.updateClipboardEnabled(false)
        store.updateLanClientEnabled(false)
        store.upsertCustomHotkey(
            CustomHotkey(7L, "粘贴", listOf(HotkeyStep(0x02, 0x56))),
        )
        store.upsertLanPair(
            LanPair(
                pcId = hexId(1),
                name = "工作站",
                addresses = listOf("192.168.98.155"),
                port = 47821,
                token = token,
                lastTransport = "bt",
                lastUsedAt = 777L,
            ),
        )

        awaitFile(settingsFile(dir)) { json ->
            json.optInt("version", 0) == 4 &&
                kotlin.math.abs((json.optJSONObject("touchpad")?.optDouble("sensitivity") ?: 0.0) - 2.2) < 0.001 &&
                json.optJSONArray("customHotkeys")?.length() == 1 &&
                json.optJSONArray("lanPairs")?.length() == 1 &&
                json.optString("themeMode") == "dark"
        }

        val reloaded = newStore(dir)
        assertEquals(2.2f, reloaded.config.sensitivity, 0.001f)
        assertTrue(reloaded.config.naturalScroll)
        assertEquals(40f, reloaded.config.scrollThreshold, 0.001f)
        assertEquals(0.35f, reloaded.soundVolume, 0.001f)
        assertEquals(0.6f, reloaded.vibrationIntensity, 0.001f)
        assertEquals(MiThemeMode.Dark, reloaded.themeMode)
        assertFalse(reloaded.clipboardEnabled)
        assertFalse(reloaded.lanClientEnabled)

        assertEquals(1, reloaded.customHotkeys.size)
        val hotkey = reloaded.customHotkeys.single()
        assertEquals(7L, hotkey.id)
        assertEquals("粘贴", hotkey.label)
        assertEquals(listOf(HotkeyStep(0x02, 0x56)), hotkey.steps)

        assertEquals(1, reloaded.lanPairs.size)
        val pair = reloaded.lanPairs.single()
        assertEquals("工作站", pair.name)
        assertEquals(listOf("192.168.98.155"), pair.addresses)
        assertEquals(47821, pair.port)
        assertTrue(pair.token.contentEquals(token))
        assertEquals("bt", pair.lastTransport)
        assertEquals(777L, pair.lastUsedAt)
        assertEquals(store.schemeLibrary.activeSchemeId, reloaded.schemeLibrary.activeSchemeId)
    }

    @Test
    fun v4_customMouseHotkey_roundTripsReservedVks() {
        val dir = newDir()
        val store = newStore(dir)
        store.upsertCustomHotkey(
            CustomHotkey(
                8L,
                "左键+滚轮下",
                listOf(
                    HotkeyStep(0, CustomMouseKeys.LEFT),
                    HotkeyStep(0, CustomMouseKeys.WHEEL_DOWN),
                ),
            ),
        )

        awaitFile(settingsFile(dir)) { json ->
            json.optInt("version", 0) == 4 &&
                json.optJSONArray("customHotkeys")?.length() == 1
        }

        val reloaded = newStore(dir)
        val hotkey = reloaded.customHotkeys.single()
        assertEquals(8L, hotkey.id)
        assertEquals("左键+滚轮下", hotkey.label)
        assertEquals(
            listOf(
                HotkeyStep(0, CustomMouseKeys.LEFT),
                HotkeyStep(0, CustomMouseKeys.WHEEL_DOWN),
            ),
            hotkey.steps,
        )
    }

    @Test
    fun v4_malformedFields_areClampedOrDropped() {
        val dir = newDir()
        val goodPc = hexId(2)
        val validToken = validToken()
        val fixture = JSONObject().apply {
            put("version", 4)
            put(
                "touchpad",
                JSONObject().apply {
                    put("sensitivity", 99.0)
                    put("naturalScroll", true)
                    put("scrollThreshold", 1.0)
                },
            )
            put("soundVolume", 2.0)
            put("vibrationIntensity", -1.0)
            put("themeMode", "neon")
            put("lanDeviceId", "not-hex")
            put("lastPcId", "bad-id")
            put("lanClientEnabled", false)
            put(
                "customHotkeys",
                JSONArray()
                    .put(
                        JSONObject().apply {
                            put("id", 42L)
                            put("label", "有效")
                            put("steps", JSONArray().put(JSONObject().apply {
                                put("mods", 2)
                                put("vk", 65)
                            }))
                        },
                    )
                    .put(
                        JSONObject().apply {
                            put("id", 43L)
                            put("label", "越界 vk")
                            put("steps", JSONArray().put(JSONObject().apply {
                                put("mods", 2)
                                put("vk", 0)
                            }))
                        },
                    )
                    .put(
                        JSONObject().apply {
                            put("id", 0L)
                            put("label", "无 id")
                            put("steps", JSONArray().put(JSONObject().apply {
                                put("mods", 1)
                                put("vk", 65)
                            }))
                        },
                    ),
            )
            put(
                "lanPairs",
                JSONArray()
                    .put(JSONObject().apply {
                        put("pcId", "nothex")
                        put("token", validToken)
                    })
                    .put(JSONObject().apply {
                        put("pcId", goodPc)
                        put(
                            "token",
                            Base64.getEncoder().encodeToString(ByteArray(31)),
                        )
                    })
                    .put(JSONObject().apply {
                        put("pcId", goodPc)
                        put("token", validToken)
                        put("port", 70000)
                    })
                    .put(
                        JSONObject().apply {
                            put("pcId", goodPc)
                            put("name", "")
                            put("token", validToken)
                            put("port", 47821)
                            put("lastTransport", "weird")
                            put("lastUsedAt", 123L)
                            put(
                                "addresses",
                                JSONArray().apply {
                                    put("192.168.1.5")
                                    put("999.1.1.1")
                                    put("192.168.1.6")
                                    put("192.168.1.7")
                                    put("192.168.1.8")
                                    put("192.168.1.9")
                                },
                            )
                        },
                    ),
            )
        }
        settingsFile(dir).writeText(fixture.toString())

        val store = newStore(dir)
        assertEquals(3f, store.config.sensitivity, 0.001f)
        assertTrue(store.config.naturalScroll)
        assertEquals(8f, store.config.scrollThreshold, 0.001f)
        assertEquals(1f, store.soundVolume, 0.001f)
        assertEquals(0f, store.vibrationIntensity, 0.001f)
        assertEquals(MiThemeMode.System, store.themeMode)
        assertFalse(store.lanClientEnabled)
        assertTrue(store.lanDeviceId.matches(Regex("[0-9a-f]{32}")))
        assertNull(store.lastPcId)

        assertEquals(1, store.customHotkeys.size)
        assertEquals(42L, store.customHotkeys.single().id)

        assertEquals(1, store.lanPairs.size)
        val pair = store.lanPairs.single()
        assertEquals(goodPc, pair.pcId)
        assertEquals("PC", pair.name)
        assertEquals("lan", pair.lastTransport)
        assertEquals(
            listOf("192.168.1.5", "192.168.1.6", "192.168.1.7", "192.168.1.8"),
            pair.addresses,
        )
        assertEquals(32, pair.token.size)
        assertNotNull(store.schemeLibrary.activeScheme)
    }

    @Test
    fun lanPairAndHotkeyCapacity_evictsOldestAndIgnoresOverflow() {
        val dir = newDir()
        val store = newStore(dir)
        val token = ByteArray(32) { 3 }
        for (i in 0 until 5) {
            store.upsertLanPair(
                LanPair(
                    pcId = hexId(10 + i),
                    name = "PC-$i",
                    addresses = listOf("192.168.1.${i + 2}"),
                    port = 47821,
                    token = token,
                    lastUsedAt = (i + 1).toLong(),
                ),
            )
        }
        assertEquals(4, store.lanPairs.size)
        assertFalse(store.lanPairs.any { it.pcId == hexId(10) })
        assertEquals(
            listOf(hexId(11), hexId(12), hexId(13), hexId(14)),
            store.lanPairs.map { it.pcId },
        )

        store.upsertLanPair(
            LanPair(
                pcId = hexId(11),
                name = "改名",
                addresses = listOf("192.168.1.20"),
                port = 47821,
                token = ByteArray(32) { 9 },
                lastUsedAt = 99L,
            ),
        )
        assertEquals(4, store.lanPairs.size)
        val renamed = store.lanPairs.first { it.pcId == hexId(11) }
        assertEquals("改名", renamed.name)
        assertEquals(99L, renamed.lastUsedAt)

        for (i in 0 until MAX_CUSTOM_HOTKEYS) {
            store.upsertCustomHotkey(
                CustomHotkey(1000L + i, "键$i", listOf(HotkeyStep(0, 65 + i))),
            )
        }
        assertEquals(MAX_CUSTOM_HOTKEYS, store.customHotkeys.size)
        store.upsertCustomHotkey(
            CustomHotkey(9999L, "溢出", listOf(HotkeyStep(0, 65))),
        )
        assertEquals(MAX_CUSTOM_HOTKEYS, store.customHotkeys.size)
        assertTrue(store.customHotkeys.none { it.id == 9999L })

        store.upsertCustomHotkey(
            CustomHotkey(1000L, "改键", listOf(HotkeyStep(1, 90))),
        )
        assertEquals(MAX_CUSTOM_HOTKEYS, store.customHotkeys.size)
        assertEquals("改键", store.customHotkeys.first { it.id == 1000L }.label)
    }
}