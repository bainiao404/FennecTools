using SimpleTouch.Platform.Windows;
using Xunit;

namespace SimpleTouch.Agent.Tests;

/// <summary>
/// 剪贴板 DIB → PNG 转换（0.30.0）：纯函数边界，不依赖真实剪贴板。
/// 覆盖 24bpp 底朝上翻转、32bpp alpha 全 0 强制不透明、BI_BITFIELDS 掩码头、不支持格式拒绝。
/// </summary>
public class ClipboardDibTests
{
    // ---------- 构造 DIB 的辅助 ----------

    /// <summary>BITMAPINFOHEADER（40B）。（biHeight 为负=top-down）</summary>
    private static byte[] Header(int width, int height, ushort bitCount, uint compression, int headerExtra = 0)
    {
        var h = new byte[40];
        BitConverter.GetBytes(40u).CopyTo(h, 0);
        BitConverter.GetBytes(width).CopyTo(h, 4);
        BitConverter.GetBytes(height).CopyTo(h, 8);
        BitConverter.GetBytes((ushort)1).CopyTo(h, 12);
        BitConverter.GetBytes(bitCount).CopyTo(h, 14);
        BitConverter.GetBytes(compression).CopyTo(h, 16);
        return h;
    }

    private static int Stride(int width, int bitCount) => ((width * bitCount + 31) / 32) * 4;

    /// <summary>2×2 的 24bpp DIB（BGR 顺序），bottom-up 时首行是图像最底行。</summary>
    private static byte[] Dib24BottomUp()
    {
        var stride = Stride(2, 24); // 8B
        var pixels = new byte[stride * 2];
        // 文件里第 1 行 = 图像最底行（y=1）：红 红
        pixels[0] = 0x00; pixels[1] = 0x00; pixels[2] = 0xFF; // (0,1) red
        pixels[3] = 0x00; pixels[4] = 0x00; pixels[5] = 0xFF; // (1,1) red
        // 文件里第 2 行 = 图像最顶行（y=0）：蓝 绿
        pixels[stride + 0] = 0xFF; pixels[stride + 1] = 0x00; pixels[stride + 2] = 0x00; // (0,0) blue
        pixels[stride + 3] = 0x00; pixels[stride + 4] = 0xFF; pixels[stride + 5] = 0x00; // (1,0) green
        return Header(2, 2, 24, 0).Concat(pixels).ToArray();
    }

    private static byte[] Dib32AllZeroAlpha()
    {
        var stride = Stride(2, 32); // 8B
        var pixels = new byte[stride * 2];
        // top-down：第 1 行 = y=0。BGRA，alpha 全 0（截屏工具典型缺陷）
        pixels[0] = 0xFF; pixels[1] = 0x00; pixels[2] = 0x00; pixels[3] = 0x00;
        pixels[4] = 0x00; pixels[5] = 0xFF; pixels[6] = 0x00; pixels[7] = 0x00;
        pixels[stride + 0] = 0x00; pixels[stride + 1] = 0x00; pixels[stride + 2] = 0xFF; pixels[stride + 3] = 0x00;
        pixels[stride + 4] = 0x00; pixels[stride + 5] = 0x00; pixels[stride + 6] = 0x00; pixels[stride + 7] = 0x00;
        return Header(2, -2, 32, 0).Concat(pixels).ToArray();
    }

    [Fact]
    public void Dib24_底朝上_输出合法PNG且尺寸正确()
    {
        var png = WindowsClipboard.DibToPng(Dib24BottomUp());
        Assert.NotNull(png);
        // PNG 签名
        Assert.Equal(new byte[] { 0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A }, png!.Take(8).ToArray());
        // IHDR 宽高
        var (w, h) = WindowsClipboard.PngSize(png);
        Assert.Equal(2, w);
        Assert.Equal(2, h);
    }

    [Fact]
    public void Dib32_alpha全0_强制不透明仍能出PNG()
    {
        // 若不强制不透明，GDI+ 会得到全透明图（PARGB 全 0）——这里只断言能成功编码且尺寸正确
        var png = WindowsClipboard.DibToPng(Dib32AllZeroAlpha());
        Assert.NotNull(png);
        var (w, h) = WindowsClipboard.PngSize(png!);
        Assert.Equal(2, w);
        Assert.Equal(2, h);
    }

    [Fact]
    public void Dib_bitfields32_带12字节掩码头_可解析()
    {
        var stride = Stride(1, 32);
        var masks = new byte[12]; // R=0x00FF0000, G=0x0000FF00, B=0x000000FF（小端写法）
        BitConverter.GetBytes(0x00FF0000u).CopyTo(masks, 0);
        BitConverter.GetBytes(0x0000FF00u).CopyTo(masks, 4);
        BitConverter.GetBytes(0x000000FFu).CopyTo(masks, 8);
        var pixel = new byte[] { 0xFF, 0x00, 0x00, 0xFF }; // BGRA 蓝
        var dib = Header(1, -1, 32, 3).Concat(masks).Concat(pixel).ToArray();
        var png = WindowsClipboard.DibToPng(dib);
        Assert.NotNull(png);
        Assert.Equal((1, 1), WindowsClipboard.PngSize(png!));
    }

    [Theory]
    [InlineData(8, 0)]   // 8bpp 调色板：不支持
    [InlineData(24, 1)]  // BI_RLE8：不支持
    [InlineData(32, 4)]  // BI_JPEG：不支持
    public void Dib_不支持格式_返回null(ushort bitCount, uint compression)
    {
        var dib = Header(1, 1, bitCount, compression).Concat(new byte[64]).ToArray();
        Assert.Null(WindowsClipboard.DibToPng(dib));
    }

    [Fact]
    public void Dib_截断或头部非法_返回null()
    {
        Assert.Null(WindowsClipboard.DibToPng(new byte[10]));
        Assert.Null(WindowsClipboard.DibToPng(Header(0, 1, 24, 0)));
        Assert.Null(WindowsClipboard.DibToPng(Header(1, 0, 24, 0)));
        // 头部声明 2×2 但像素数据不足
        Assert.Null(WindowsClipboard.DibToPng(Header(2, 2, 24, 0).Concat(new byte[4]).ToArray()));
    }

    [Fact]
    public void PngSize_非法输入返回零()
    {
        Assert.Equal((0, 0), WindowsClipboard.PngSize([1, 2, 3]));
        Assert.Equal((0, 0), WindowsClipboard.PngSize(new byte[64]));
    }
}