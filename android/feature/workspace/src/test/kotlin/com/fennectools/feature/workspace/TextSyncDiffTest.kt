package com.fennectools.feature.workspace

import org.junit.Assert.assertEquals
import org.junit.Test

/** 文本组件实时同步差分单测（纯 JVM）：插入/回删/替换/组词语义。 */
class TextSyncDiffTest {

    @Test
    fun `空到非空 全量直注`() {
        assertEquals(0 to "hello", TextSyncDiff.diff("", "hello"))
    }

    @Test
    fun `追加 只发增量`() {
        assertEquals(0 to "3", TextSyncDiff.diff("hello12", "hello123"))
    }

    @Test
    fun `尾部回删 按码点计回删数`() {
        assertEquals(3 to "", TextSyncDiff.diff("hello123", "hello"))
    }

    @Test
    fun `中部替换 先回删后直注`() {
        assertEquals(3 to "xyz", TextSyncDiff.diff("abcdef", "abxyzf"))
    }

    @Test
    fun `清空 全部回删`() {
        assertEquals(5 to "", TextSyncDiff.diff("hello", ""))
    }

    @Test
    fun `相同文本 无动作`() {
        assertEquals(0 to "", TextSyncDiff.diff("你好", "你好"))
    }

    @Test
    fun `emoji 代理对按 1 个码点计回删`() {
        // 😀 = 2 个 char 但 1 个码点——PC 端一次退格删一个字形
        assertEquals(1 to "好", TextSyncDiff.diff("hi😀", "hi好"))
    }

    @Test
    fun `中文候选上屏 逐段直注`() {
        assertEquals(0 to "你好", TextSyncDiff.diff("", "你好"))
        assertEquals(0 to "世界", TextSyncDiff.diff("你好", "你好世界"))
    }
}
