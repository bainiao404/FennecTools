using System.Text;
using SimpleTouch.Core.Config;
using SimpleTouch.Core.Folders;
using SimpleTouch.Platform.Windows.Folders;
using SimpleTouch.Core.Protocol;
using Xunit;

namespace SimpleTouch.Agent.Tests;

/// <summary>0.36.0 共享文件夹纯逻辑单测：路径沙箱/列表分页/类型判定/文本预览/配置清洗/identity。</summary>
public class FolderTests
{
    private static string TempRoot()
    {
        var dir = Path.Combine(Path.GetTempPath(), $"st-folder-{Guid.NewGuid():N}");
        Directory.CreateDirectory(dir);
        return dir;
    }

    private static SharedFolderSetting Root(string path) =>
        new() { Id = FolderIdentity.ComputeRootId(path), Name = "root", Path = path };

    private static void Cleanup(string dir)
    {
        try { Directory.Delete(dir, true); } catch { /* 测试清理尽力而为 */ }
    }

    [Theory]
    [InlineData("sub/a.txt", "sub/a.txt")]
    [InlineData("sub\\a.txt", "sub/a.txt")]
    [InlineData("文档/图片.png", "文档/图片.png")]
    [InlineData("", "")]
    public void 相对路径规范化_分隔符统一(string input, string expected)
    {
        Assert.True(FolderPathPolicy.TryNormalizeRelative(input, out var normalized, out _, out var error));
        Assert.Equal(expected, normalized);
        Assert.Equal(FolderPathError.None, error);
    }

    [Theory]
    [InlineData("..")]
    [InlineData("../secret.txt")]
    [InlineData("/etc/passwd")]
    [InlineData("\\\\server\\share")]
    [InlineData("C:\\Windows")]
    [InlineData("a/../b")]
    [InlineData("a//b")]
    [InlineData("a/./b")]
    [InlineData("file.txt:stream")]
    [InlineData("a\\")]
    public void 相对路径规范化_拒绝穿越绝对与ADS(string input)
    {
        Assert.False(FolderPathPolicy.TryNormalizeRelative(input, out _, out _, out var error));
        Assert.True(error is FolderPathError.Denied or FolderPathError.TooDeep);
    }

    [Fact]
    public void 相对路径规范化_深度上限()
    {
        var deep = string.Join("/", Enumerable.Repeat("a", 17));
        Assert.False(FolderPathPolicy.TryNormalizeRelative(deep, out _, out _, out var error));
        Assert.Equal(FolderPathError.TooDeep, error);
    }

    [Fact]
    public void 路径解析_root内文件与目录_通过校验()
    {
        var root = TempRoot();
        try
        {
            Directory.CreateDirectory(Path.Combine(root, "sub"));
            File.WriteAllText(Path.Combine(root, "sub", "a.txt"), "hello");
            var setting = Root(root);

            Assert.True(FolderPathPolicy.TryResolve(setting, "sub/a.txt", true, out var file, out var err));
            Assert.Equal(FolderPathError.None, err);
            Assert.False(file.IsDirectory);
            Assert.EndsWith("a.txt", file.FullPath);

            Assert.True(FolderPathPolicy.TryResolve(setting, "sub", true, out var dir, out _));
            Assert.True(dir.IsDirectory);

            Assert.True(FolderPathPolicy.TryResolve(setting, "", true, out var rootPath, out _));
            Assert.Equal(FolderIdentity.NormalizeRootPath(root), rootPath.FullPath);
        }
        finally { Cleanup(root); }
    }

    [Fact]
    public void 路径解析_穿越与不存在_拒绝()
    {
        var root = TempRoot();
        try
        {
            var setting = Root(root);
            Assert.False(FolderPathPolicy.TryResolve(setting, "../x", true, out _, out var err));
            Assert.Equal(FolderPathError.Denied, err);
            Assert.False(FolderPathPolicy.TryResolve(setting, "missing.txt", true, out _, out err));
            Assert.Equal(FolderPathError.NotFound, err);
        }
        finally { Cleanup(root); }
    }

    [Fact]
    public void 目录列表_目录优先排序_类型标志与分页()
    {
        var root = TempRoot();
        try
        {
            Directory.CreateDirectory(Path.Combine(root, "zeta"));
            Directory.CreateDirectory(Path.Combine(root, "alpha"));
            File.WriteAllText(Path.Combine(root, "b.png"), "png");
            File.WriteAllText(Path.Combine(root, "a.txt"), "hello");
            var hidden = Path.Combine(root, "hidden.txt");
            File.WriteAllText(hidden, "x");
            File.SetAttributes(hidden, FileAttributes.Hidden);
            var setting = Root(root);

            Assert.True(FolderPathPolicy.TryBuildListing(setting, "", 0, 200, out var page, out var err));
            Assert.Equal(FolderPathError.None, err);
            Assert.Equal(4, page.Total);
            Assert.False(page.Truncated);
            Assert.Equal(new[] { "alpha", "zeta", "a.txt", "b.png" }, page.Entries.Select(e => e.Name));

            var txt = page.Entries.Single(e => e.Name == "a.txt");
            Assert.Equal(0, txt.Flags & ProtocolConsts.Folder.EntryFlagDir);
            Assert.True((txt.Flags & ProtocolConsts.Folder.EntryFlagPreviewText) != 0);
            Assert.Equal(0, txt.Flags & ProtocolConsts.Folder.EntryFlagThumb);
            Assert.Equal("00000000000000000000000000000000", txt.ThumbId);
            Assert.Equal((ulong)5, txt.Size);

            var png = page.Entries.Single(e => e.Name == "b.png");
            Assert.True((png.Flags & ProtocolConsts.Folder.EntryFlagThumb) != 0);
            Assert.True((png.Flags & ProtocolConsts.Folder.EntryFlagPreviewImage) != 0);
            Assert.Equal(32, png.ThumbId.Length);

            Assert.True(FolderPathPolicy.TryBuildListing(setting, "", 1, 2, out var page2, out _));
            Assert.Equal(4, page2.Total);
            Assert.Equal(new[] { "zeta", "a.txt" }, page2.Entries.Select(e => e.Name));

            Assert.True(FolderPathPolicy.TryBuildListing(setting, "alpha", 0, 200, out var empty, out _));
            Assert.Empty(empty.Entries);
        }
        finally { Cleanup(root); }
    }

    [Fact]
    public void 目录列表_文件路径当目录_拒绝()
    {
        var root = TempRoot();
        try
        {
            File.WriteAllText(Path.Combine(root, "a.txt"), "x");
            Assert.False(FolderPathPolicy.TryBuildListing(Root(root), "a.txt", 0, 10, out _, out var err));
            Assert.Equal(FolderPathError.NotFound, err);
        }
        finally { Cleanup(root); }
    }

    [Fact]
    public void 文本预览_UTF8截断到码点边界_截断标志()
    {
        var root = TempRoot();
        try
        {
            var file = Path.Combine(root, "a.txt");
            File.WriteAllText(file, "你好世界", new UTF8Encoding(false));
            Assert.True(FolderText.TryReadTextPreview(file, 6, out var six, out var truncated6));
            Assert.Equal("你好", Encoding.UTF8.GetString(six));
            Assert.True(truncated6);

            Assert.True(FolderText.TryReadTextPreview(file, 7, out var seven, out var truncated7));
            Assert.Equal("你好", Encoding.UTF8.GetString(seven));
            Assert.True(truncated7);

            Assert.True(FolderText.TryReadTextPreview(file, 100, out var all, out var truncatedAll));
            Assert.Equal("你好世界", Encoding.UTF8.GetString(all));
            Assert.False(truncatedAll);
        }
        finally { Cleanup(root); }
    }

    [Fact]
    public void 文本预览_BOM剥离与二进制拒绝()
    {
        var root = TempRoot();
        try
        {
            var bom = Path.Combine(root, "bom.txt");
            File.WriteAllBytes(bom, [0xEF, 0xBB, 0xBF, .. Encoding.UTF8.GetBytes("abc")]);
            Assert.True(FolderText.TryReadTextPreview(bom, 100, out var bytes, out _));
            Assert.Equal("abc", Encoding.UTF8.GetString(bytes));

            var nul = Path.Combine(root, "nul.txt");
            File.WriteAllBytes(nul, [0x41, 0x00, 0x42]);
            Assert.False(FolderText.TryReadTextPreview(nul, 100, out _, out _));

            var bad = Path.Combine(root, "bad.txt");
            File.WriteAllBytes(bad, [0x41, 0xFF, 0x42]);
            Assert.False(FolderText.TryReadTextPreview(bad, 100, out _, out _));
        }
        finally { Cleanup(root); }
    }

    [Fact]
    public void 类型判定_图片视频与文本与可执行()
    {
        Assert.True(FolderText.CanThumbnail("a.JPG"));
        Assert.True(FolderText.CanThumbnail("a.mp4"));
        Assert.False(FolderText.CanThumbnail("a.txt"));
        Assert.True(FolderText.CanPreviewImage("a.png"));
        Assert.False(FolderText.CanPreviewImage("a.mp4"));
        Assert.True(FolderText.CanPreviewText("a.md"));
        Assert.True(FolderText.CanPreviewText("Makefile"));
        Assert.False(FolderText.CanPreviewText("a.png"));
        Assert.True(FolderText.IsBlockedExecutable("setup.exe"));
        Assert.True(FolderText.IsBlockedExecutable("a.ps1"));
        Assert.False(FolderText.IsBlockedExecutable("a.txt"));
    }

    [Fact]
    public void 配置清洗_去重与名称回落与上限()
    {
        var root = TempRoot();
        try
        {
            Directory.CreateDirectory(Path.Combine(root, "docs"));
            var list = new List<SharedFolderSetting>
            {
                new() { Path = Path.Combine(root, "docs") },
                new() { Path = Path.Combine(root, "docs") + Path.DirectorySeparatorChar },
                new() { Path = Path.Combine(root, "missing"), Name = " " },
            };
            var sanitized = FolderConfigSanitizer.Sanitize(list);
            Assert.Equal(2, sanitized.Count);
            Assert.Equal("docs", sanitized[0].Name);
            Assert.Equal(32, sanitized[0].Id.Length);
            Assert.Equal("missing", sanitized[1].Name);

            var many = Enumerable.Range(0, 20)
                .Select(i => new SharedFolderSetting { Path = Path.Combine(root, $"d{i}") })
                .ToList();
            Assert.Equal(8, FolderConfigSanitizer.Sanitize(many).Count);
            Assert.Empty(FolderConfigSanitizer.Sanitize(null));
        }
        finally { Cleanup(root); }
    }

    [Fact]
    public void Identity_路径大小写与thumb元数据稳定性()
    {
        var p1 = @"C:\Project\Docs";
        var p2 = @"c:\project\docs\";
        Assert.Equal(FolderIdentity.ComputeRootId(p1), FolderIdentity.ComputeRootId(p2));
        var thumb1 = FolderIdentity.ComputeThumbId(p1, 10, 100);
        Assert.Equal(thumb1, FolderIdentity.ComputeThumbId(p2, 10, 100));
        Assert.NotEqual(thumb1, FolderIdentity.ComputeThumbId(p1, 11, 100));
        Assert.NotEqual(thumb1, FolderIdentity.ComputeThumbId(p1, 10, 101));
    }

    [Fact]
    public void 设置往返_共享文件夹与可执行开关()
    {
        var root = TempRoot();
        var path = Path.Combine(root, "settings.json");
        try
        {
            Directory.CreateDirectory(Path.Combine(root, "docs"));
            var settings = new AgentSettings { FolderAllowOpenExecutable = true };
            settings.SharedFolders.Add(new SharedFolderSetting
            {
                Id = FolderIdentity.ComputeRootId(Path.Combine(root, "docs")),
                Name = "文档",
                Path = Path.Combine(root, "docs"),
            });
            settings.Save(path);
            var loaded = AgentSettings.LoadOrCreate(path);
            Assert.True(loaded.FolderAllowOpenExecutable);
            Assert.Single(loaded.SharedFolders);
            Assert.Equal("文档", loaded.SharedFolders[0].Name);
            Assert.Equal(FolderIdentity.NormalizeRootPath(Path.Combine(root, "docs")),
                loaded.SharedFolders[0].Path);
        }
        finally { Cleanup(root); }
    }

    [Fact]
    public void 设置加载_旧配置无文件夹键_默认空且开关关闭()
    {
        var root = TempRoot();
        var path = Path.Combine(root, "settings.json");
        try
        {
            File.WriteAllText(path, "{\n  \"moveScale\": 1.0\n}");
            var loaded = AgentSettings.LoadOrCreate(path);
            Assert.Empty(loaded.SharedFolders);
            Assert.False(loaded.FolderAllowOpenExecutable);
        }
        finally { Cleanup(root); }
    }

    [Fact]
    public async Task 服务快照_会话建立与配置热变更_推送全量()
    {
        var rootA = TempRoot();
        var rootB = TempRoot();
        try
        {
            var roots = new List<SharedFolderSetting> { Root(rootA) };
            var sent = new List<ProtocolMessage>();
            var service = new WindowsFolderService(
                rootsProvider: () => roots,
                send: message => { sent.Add(message); return Task.CompletedTask; },
                sendFile: _ => Task.CompletedTask,
                transferBusy: () => false,
                allowExecutable: () => false);
            try
            {
                service.OnSessionStarted();
                var first = Assert.IsType<FolderSyncMessage>(sent.Last());
                Assert.Single(first.Roots);
                Assert.True(first.Roots[0].Available);

                roots.Add(Root(rootB));
                service.NotifyRootsChanged();
                var second = Assert.IsType<FolderSyncMessage>(sent.Last());
                Assert.Equal(2, second.Roots.Count);
            }
            finally
            {
                service.Dispose();
            }
        }
        finally
        {
            Cleanup(rootA);
            Cleanup(rootB);
        }
        await Task.CompletedTask;
    }

}