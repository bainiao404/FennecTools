package com.fennectools.app

import com.fennectools.core.sync.*

import com.fennectools.core.audio.*

import com.fennectools.core.chat.*

import com.fennectools.core.clipboard.*

import com.fennectools.core.workspace.*

import android.app.Activity
import android.content.Intent
import android.net.Uri
import android.os.Bundle
import android.util.Log

/**
 * DEBUG-only（0.41.0 真机验收辅助）：请求 SAF 目录树并持久化授权。
 *
 * 该机型 DocumentsUI 的行不响应注入点击，只能用无障碍 ACTION_CLICK 驱动；
 * 由 instrumentation 启动本 Activity 后再点选目录，结果回到这里直接 persist，
 * 使 app UID 获得 tree 的持久读写授权（发布包不含本组件）。
 */
class SafPickProxyActivity : Activity() {
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        if (savedInstanceState == null) {
            // 直连模式：<code>am start -d &lt;tree-uri&gt; --grant-*-uri-permission -e persist true</code>
            // 系统已按 Intent flag 授出可持久授权，这里立即持久化（验收脚本用，跳过 picker UI）。
            val direct = intent?.data
            if (direct != null && intent?.getBooleanExtra(EXTRA_PERSIST, false) == true) {
                persist(direct)
                finish()
                return
            }
            startActivityForResult(
                Intent(Intent.ACTION_OPEN_DOCUMENT_TREE).apply {
                    addFlags(
                        Intent.FLAG_GRANT_READ_URI_PERMISSION or
                            Intent.FLAG_GRANT_WRITE_URI_PERMISSION or
                            Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION or
                            Intent.FLAG_GRANT_PREFIX_URI_PERMISSION,
                    )
                    // API 30 DocumentsUI: 直接打开在目标目录（配合验收脚本，免去点列表行）
                    intent.getStringExtra(EXTRA_INITIAL)?.let { putExtra("android.provider.extra.INITIAL_URI", it) }
                },
                REQUEST_TREE,
            )
        }
    }

    override fun onActivityResult(requestCode: Int, resultCode: Int, data: Intent?) {
        if (requestCode != REQUEST_TREE) return
        val uri: Uri? = data?.data
        Log.i(TAG, "picker result=$resultCode uri=$uri flags=${data?.flags}")
        if (resultCode == RESULT_OK && uri != null) persist(uri)
        finish()
    }

    private fun persist(uri: Uri) {
        runCatching {
            contentResolver.takePersistableUriPermission(
                uri,
                Intent.FLAG_GRANT_READ_URI_PERMISSION or Intent.FLAG_GRANT_WRITE_URI_PERMISSION,
            )
        }.onSuccess {
            Log.i(TAG, "persisted $uri")
        }.onFailure {
            Log.e(TAG, "persist failed for $uri", it)
        }
    }

    private companion object {
        const val EXTRA_PERSIST = "com.fennectools.app.extra.PERSIST"
        const val EXTRA_INITIAL = "com.fennectools.app.extra.INITIAL_URI"
        const val REQUEST_TREE = 41
        const val TAG = "SafPickProxy"
    }
}