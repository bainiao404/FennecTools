package com.fennectools.core.sync

/**
 * 三路合并计划器：PC inventory + 手机 inventory + baseline → 操作/冲突/baseline 更新。
 *
 * 规则与开发期设计文档（_dev/docs/folder-sync-plan.md）§6.2 一致：
 * - 首次同步两端合并；同路径不同内容按 mtime 最新者胜，平手/手机 mtime 不可靠时 PC 胜；
 * - 删除 vs 修改保留修改方（D6 优先于 D5）；
 * - 手机侧文件修改以全量 SHA-256 判断（D16）；PC 侧以 size/mtime（必要时 PC SHA）判断；
 * - 需要对比 PC 内容但 PC SHA 缺失时输出 [SyncPlan.pendingPcHashPaths]，控制器取回后重跑。
 */
object SyncPlanner {

    fun plan(
        pc: List<SyncInventoryEntry>,
        phone: List<SyncInventoryEntry>,
        baseline: List<SyncBaselineEntry> = emptyList(),
        pcShas: Map<String, String> = emptyMap(),
        options: SyncPlanOptions = SyncPlanOptions(),
    ): SyncPlan {
        val pcMap = pc.associateBy { syncPathKey(it.path) }
        val phoneMap = phone.associateBy { syncPathKey(it.path) }
        val baseMap = baseline.associateBy { syncPathKey(it.path) }

        val operations = mutableListOf<SyncOperation>()
        val conflicts = mutableListOf<SyncConflict>()
        val upserts = mutableListOf<SyncBaselineEntry>()
        val baselineDeletes = mutableListOf<String>()
        val pending = linkedSetOf<String>()
        var pulled = 0
        var pushed = 0
        var deletedPhone = 0
        var deletedPc = 0

        fun phoneChanged(entry: SyncInventoryEntry, base: SyncBaselineEntry): Boolean =
            !entry.isDir && entry.sha256 != base.phoneSha256

        fun pcChanged(entry: SyncInventoryEntry, base: SyncBaselineEntry): Boolean =
            entry.size != base.pcSize || entry.mtimeMs != base.pcMtimeMs ||
                (entry.sha256 != null && base.pcSha256 != null && entry.sha256 != base.pcSha256)

        fun baselineFor(
            path: String,
            pcEntry: SyncInventoryEntry?,
            phoneEntry: SyncInventoryEntry?,
            pcSha: String?,
            phoneSha: String?,
        ): SyncBaselineEntry {
            val pcSource = pcEntry ?: phoneEntry
            val phoneSource = phoneEntry ?: pcEntry
            val isDir = pcEntry?.isDir ?: phoneEntry?.isDir ?: false
            return SyncBaselineEntry(
                path = path,
                isDir = isDir,
                pcSize = pcSource?.size ?: 0,
                pcMtimeMs = pcSource?.mtimeMs ?: 0,
                pcSha256 = if (isDir) null else (pcEntry?.sha256 ?: pcSha ?: phoneSha),
                phoneSize = phoneSource?.size ?: 0,
                phoneMtimeMs = phoneSource?.mtimeMs ?: 0,
                phoneSha256 = if (isDir) null else (phoneEntry?.sha256 ?: phoneSha ?: pcSha),
            )
        }

        val keys = (pcMap.keys + phoneMap.keys + baseMap.keys).toSortedSet()
        for (key in keys) {
            val pcEntry = pcMap[key]
            val phoneEntry = phoneMap[key]
            val base = baseMap[key]
            val path = phoneEntry?.path ?: pcEntry?.path ?: base?.path ?: key

            if (pcEntry == null && phoneEntry == null) {
                baselineDeletes.add(path)
                continue
            }

            if (base == null) {
                when {
                    phoneEntry == null && pcEntry != null -> {
                        if (pcEntry.isDir) {
                            operations.add(SyncOperation.CreatePhoneDir(path))
                        } else {
                            operations.add(
                                SyncOperation.PullFile(path, pcEntry.size, pcEntry.mtimeMs),
                            )
                            pulled++
                        }
                        upserts.add(baselineFor(path, pcEntry, null, pcEntry.sha256, null))
                    }
                    pcEntry == null && phoneEntry != null -> {
                        if (phoneEntry.isDir) {
                            operations.add(SyncOperation.MkdirPc(path))
                        } else {
                            operations.add(
                                SyncOperation.PushFile(
                                    path, phoneEntry.size, phoneEntry.mtimeMs,
                                    phoneEntry.sha256 ?: "",
                                ),
                            )
                            pushed++
                        }
                        upserts.add(baselineFor(path, phoneEntry, phoneEntry, phoneEntry.sha256, phoneEntry.sha256))
                    }
                    pcEntry != null && phoneEntry != null -> {
                        if (pcEntry.isDir != phoneEntry.isDir) {
                            conflicts.add(
                                SyncConflict(
                                    path, SyncConflictKind.TYPE_MISMATCH, SyncConflictWinner.PC,
                                    "同名路径类型不一致（PC=${if (pcEntry.isDir) "目录" else "文件"}，手机=${if (phoneEntry.isDir) "目录" else "文件"}）",
                                ),
                            )
                            continue
                        }
                        if (pcEntry.isDir) {
                            upserts.add(baselineFor(path, pcEntry, phoneEntry, null, null))
                            continue
                        }
                        val pcSha = pcEntry.sha256 ?: pcShas[key]
                        if (pcSha == null) {
                            pending.add(path)
                            continue
                        }
                        if (pcSha == phoneEntry.sha256) {
                            upserts.add(baselineFor(path, pcEntry, phoneEntry, pcSha, phoneEntry.sha256))
                            continue
                        }
                        val winner = conflictWinner(pcEntry, phoneEntry, options)
                        conflicts.add(
                            SyncConflict(
                                path, SyncConflictKind.BOTH_NEW, winner,
                                "首次同步同名不同内容（PC mtime=${pcEntry.mtimeMs}，手机 mtime=${phoneEntry.mtimeMs}）",
                            ),
                        )
                        applyConflictWinner(
                            winner, path, pcEntry, phoneEntry, pcSha,
                            { operations.add(SyncOperation.PullFile(path, pcEntry.size, pcEntry.mtimeMs)); pulled++ },
                            {
                                operations.add(
                                    SyncOperation.PushFile(
                                        path, phoneEntry.size, phoneEntry.mtimeMs,
                                        phoneEntry.sha256 ?: "",
                                    ),
                                )
                                pushed++
                            },
                        )
                        upserts.add(
                            baselineFor(
                                path,
                                if (winner == SyncConflictWinner.PC) pcEntry else null,
                                if (winner == SyncConflictWinner.PHONE) phoneEntry else null,
                                if (winner == SyncConflictWinner.PC) pcSha else null,
                                if (winner == SyncConflictWinner.PHONE) phoneEntry.sha256 else null,
                            ),
                        )
                    }
                }
                continue
            }

            // baseline 已存在
            if (pcEntry == null && phoneEntry == null) {
                baselineDeletes.add(path)
                continue
            }

            if (pcEntry == null && phoneEntry != null) {
                if (phoneEntry.isDir != base.isDir) {
                    conflicts.add(
                        SyncConflict(path, SyncConflictKind.TYPE_MISMATCH, SyncConflictWinner.PHONE, "目录/文件类型变化"),
                    )
                    continue
                }
                if (phoneEntry.isDir) {
                    operations.add(SyncOperation.DeletePhone(path))
                    deletedPhone++
                    baselineDeletes.add(path)
                    continue
                }
                if (phoneChanged(phoneEntry, base)) {
                    conflicts.add(
                        SyncConflict(
                            path, SyncConflictKind.DELETE_VS_MODIFY, SyncConflictWinner.PHONE,
                            "PC 已删除，手机已修改 → 保留手机并回传",
                        ),
                    )
                    operations.add(
                        SyncOperation.PushFile(
                            path, phoneEntry.size, phoneEntry.mtimeMs, phoneEntry.sha256 ?: "",
                        ),
                    )
                    pushed++
                    upserts.add(baselineFor(path, phoneEntry, phoneEntry, phoneEntry.sha256, phoneEntry.sha256))
                } else {
                    operations.add(SyncOperation.DeletePhone(path))
                    deletedPhone++
                    baselineDeletes.add(path)
                }
                continue
            }

            if (phoneEntry == null && pcEntry != null) {
                if (pcEntry.isDir != base.isDir) {
                    conflicts.add(
                        SyncConflict(path, SyncConflictKind.TYPE_MISMATCH, SyncConflictWinner.PC, "目录/文件类型变化"),
                    )
                    continue
                }
                if (pcEntry.isDir) {
                    operations.add(SyncOperation.DeletePc(path))
                    deletedPc++
                    baselineDeletes.add(path)
                    continue
                }
                val pcSha = pcEntry.sha256 ?: pcShas[key]
                if (pcChanged(pcEntry, base) && pcEntry.sha256 == null && base.pcSha256 != null && pcSha == null) {
                    pending.add(path)
                    continue
                }
                val contentChanged = pcChanged(pcEntry, base) &&
                    (base.pcSha256 == null || pcSha == null || pcSha != base.pcSha256)
                if (contentChanged) {
                    conflicts.add(
                        SyncConflict(
                            path, SyncConflictKind.DELETE_VS_MODIFY, SyncConflictWinner.PC,
                            "手机已删除，PC 已修改 → 保留 PC 并回传",
                        ),
                    )
                    operations.add(SyncOperation.PullFile(path, pcEntry.size, pcEntry.mtimeMs))
                    pulled++
                    upserts.add(baselineFor(path, pcEntry, null, pcSha, null))
                } else {
                    operations.add(SyncOperation.DeletePc(path))
                    deletedPc++
                    baselineDeletes.add(path)
                }
                continue
            }

            val pcEntry2 = pcEntry ?: continue
            val phoneEntry2 = phoneEntry ?: continue
            if (pcEntry2.isDir != phoneEntry2.isDir || pcEntry2.isDir != base.isDir) {
                conflicts.add(
                    SyncConflict(path, SyncConflictKind.TYPE_MISMATCH, SyncConflictWinner.PC, "目录/文件类型变化"),
                )
                continue
            }
            if (pcEntry2.isDir) {
                upserts.add(baselineFor(path, pcEntry2, phoneEntry2, null, null))
                continue
            }

            val pChanged = phoneChanged(phoneEntry2, base)
            val pcSha = pcEntry2.sha256 ?: pcShas[key]
            val pcMetaChanged = pcChanged(pcEntry2, base)
            val pcChangedKnown = when {
                !pcMetaChanged -> false
                base.pcSha256 != null && pcSha != null -> pcSha != base.pcSha256
                else -> null
            }
            if (pChanged && pcMetaChanged && pcChangedKnown == null && pcSha == null) {
                pending.add(path)
                continue
            }
            val pcActuallyChanged = pcMetaChanged && (pcChangedKnown ?: true)
            when {
                !pChanged && !pcActuallyChanged -> {
                    upserts.add(baselineFor(path, pcEntry2, phoneEntry2, pcSha, phoneEntry2.sha256))
                }
                pChanged && !pcActuallyChanged -> {
                    operations.add(
                        SyncOperation.PushFile(
                            path, phoneEntry2.size, phoneEntry2.mtimeMs, phoneEntry2.sha256 ?: "",
                        ),
                    )
                    pushed++
                    upserts.add(baselineFor(path, phoneEntry2, phoneEntry2, phoneEntry2.sha256, phoneEntry2.sha256))
                }
                !pChanged && pcActuallyChanged -> {
                    operations.add(SyncOperation.PullFile(path, pcEntry2.size, pcEntry2.mtimeMs))
                    pulled++
                    upserts.add(baselineFor(path, pcEntry2, null, pcSha, null))
                }
                else -> {
                    if (pcSha == null) {
                        pending.add(path)
                        continue
                    }
                    if (pcSha == phoneEntry2.sha256) {
                        upserts.add(baselineFor(path, pcEntry2, phoneEntry2, pcSha, phoneEntry2.sha256))
                        continue
                    }
                    val winner = conflictWinner(pcEntry2, phoneEntry2, options)
                    conflicts.add(
                        SyncConflict(
                            path, SyncConflictKind.BOTH_CHANGED, winner,
                            "两端同时修改（PC mtime=${pcEntry2.mtimeMs}，手机 mtime=${phoneEntry2.mtimeMs}）",
                        ),
                    )
                    applyConflictWinner(
                        winner, path, pcEntry2, phoneEntry2, pcSha,
                        { operations.add(SyncOperation.PullFile(path, pcEntry2.size, pcEntry2.mtimeMs)); pulled++ },
                        {
                            operations.add(
                                SyncOperation.PushFile(
                                    path, phoneEntry2.size, phoneEntry2.mtimeMs,
                                    phoneEntry2.sha256 ?: "",
                                ),
                            )
                            pushed++
                        },
                    )
                    upserts.add(
                        baselineFor(
                            path,
                            if (winner == SyncConflictWinner.PC) pcEntry2 else null,
                            if (winner == SyncConflictWinner.PHONE) phoneEntry2 else null,
                            if (winner == SyncConflictWinner.PC) pcSha else null,
                            if (winner == SyncConflictWinner.PHONE) phoneEntry2.sha256 else null,
                        ),
                    )
                }
            }
        }

        return SyncPlan(
            operations = operations,
            conflicts = conflicts,
            baselineUpserts = upserts,
            baselineDeletes = baselineDeletes,
            stats = SyncStats(
                pulled = pulled,
                pushed = pushed,
                deletedPhone = deletedPhone,
                deletedPc = deletedPc,
                conflicts = conflicts.size,
            ),
            pendingPcHashPaths = pending.toList(),
        )
    }

    private fun conflictWinner(
        pcEntry: SyncInventoryEntry,
        phoneEntry: SyncInventoryEntry,
        options: SyncPlanOptions,
    ): SyncConflictWinner {
        if (!options.phoneMtimeReliable) return SyncConflictWinner.PC
        return when {
            pcEntry.mtimeMs > phoneEntry.mtimeMs -> SyncConflictWinner.PC
            phoneEntry.mtimeMs > pcEntry.mtimeMs -> SyncConflictWinner.PHONE
            else -> SyncConflictWinner.PC
        }
    }

    private inline fun applyConflictWinner(
        winner: SyncConflictWinner,
        path: String,
        pcEntry: SyncInventoryEntry,
        phoneEntry: SyncInventoryEntry,
        pcSha: String?,
        pull: () -> Unit,
        push: () -> Unit,
    ) {
        when (winner) {
            SyncConflictWinner.PC -> pull()
            SyncConflictWinner.PHONE -> push()
        }
    }
}
