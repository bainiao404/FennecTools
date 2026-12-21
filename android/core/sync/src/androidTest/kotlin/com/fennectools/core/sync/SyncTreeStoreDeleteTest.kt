package com.fennectools.core.sync

import android.net.Uri
import androidx.documentfile.provider.DocumentFile
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Assume.assumeTrue
import org.junit.Test
import org.junit.runner.RunWith

/** 同步目录 SAF 删除原语（需要真机已授予 tree 授权；无授权时跳过）。 */
@RunWith(AndroidJUnit4::class)
class SyncTreeStoreDeleteTest {
    @Test
    fun deleteProbeFile() {
        val ctx = InstrumentationRegistry.getInstrumentation().targetContext
        val uri = Uri.parse(
            "content://com.android.externalstorage.documents/tree/primary%3Ast-sync-e2e",
        )
        val store = SyncTreeStore(ctx, uri)
        assumeTrue("需要 /sdcard/st-sync-e2e 的持久授权", store.isAvailable())
        val root = DocumentFile.fromTreeUri(ctx, uri)!!
        val doc = root.createFile("text/plain", "delete-probe.txt")
        assertNotNull("创建探针文件失败", doc)
        assertNotNull("document() 找不到探针文件", store.document("delete-probe.txt"))
        assertTrue("delete() 返回失败", store.delete("delete-probe.txt"))
        assertNull("删除后 document() 仍能读到", store.document("delete-probe.txt"))
    }
}
