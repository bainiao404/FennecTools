using SimpleTouch.Platform.Windows;
using SimpleTouch.Platform.Windows.Imaging;
using Xunit;

namespace SimpleTouch.Agent.Tests;

/// <summary>
/// GDI+ PNG→DIB（0.31.0）：快捷粘贴把手机图片写回 PC 剪贴板的 CF_DIB 转换。
/// 覆盖 PNG 解码 + BMP 编码 + 剥文件头、DIB 头字段、与 DibToPng 的尺寸回环、损坏输入拒绝。
/// </summary>
public class GdiPngTests
{
    /// <summary>生成 2×2 不透明 PNG（PARGB BGRA：蓝、绿 / 红、白）。</summary>
    private static byte[] SamplePng()
    {
        var pixels = new byte[2 * 2 * 4];
        // (0,0) 蓝
        pixels[0] = 0xFF; pixels[1] = 0x00; pixels[2] = 0x00; pixels[3] = 0xFF;
        // (1,0) 绿
        pixels[4] = 0x00; pixels[5] = 0xFF; pixels[6] = 0x00; pixels[7] = 0xFF;
        // (0,1) 红
        pixels[8] = 0x00; pixels[9] = 0x00; pixels[10] = 0xFF; pixels[11] = 0xFF;
        // (1,1) 白
        pixels[12] = 0xFF; pixels[13] = 0xFF; pixels[14] = 0xFF; pixels[15] = 0xFF;
        var png = GdiPng.EncodePngFromPargb(2, 2, pixels);
        Assert.NotNull(png);
        return png!;
    }

    [Fact]
    public void PngToDib_合法PNG_输出DIB头字段正确()
    {
        var dib = GdiPng.PngToDib(SamplePng());
        Assert.NotNull(dib);

        // BMP 文件头已剥掉：首 4 字节必须是 BITMAPINFOHEADER 的 biSize（而不是 'BM'）
        Assert.False(dib![0] == (byte)'B' && dib[1] == (byte)'M');
        var headerSize = BitConverter.ToUInt32(dib, 0);
        Assert.True(headerSize >= 40, $"biSize={headerSize}");
        Assert.True(BitConverter.ToInt32(dib, 4) == 2,
            $"width={BitConverter.ToInt32(dib, 4)} len={dib.Length} hex={Convert.ToHexString(dib.AsSpan(0, Math.Min(64, dib.Length)))}");
        Assert.Equal(2, Math.Abs(BitConverter.ToInt32(dib, 8)));
        Assert.Equal((ushort)1, BitConverter.ToUInt16(dib, 12));
        var bitCount = BitConverter.ToUInt16(dib, 14);
        Assert.Contains(bitCount, new ushort[] { 24, 32 });
    }

    [Fact]
    public void PngToDib_与DibToPng回环_尺寸一致()
    {
        var dib = GdiPng.PngToDib(SamplePng());
        Assert.NotNull(dib);
        var png = WindowsClipboard.DibToPng(dib!);
        Assert.NotNull(png);
        var (w, h) = WindowsClipboard.PngSize(png!);
        Assert.Equal(2, w);
        Assert.Equal(2, h);
    }

    [Fact]
    public void PngToDib_非PNG_返回null()
    {
        Assert.Null(GdiPng.PngToDib([0, 1, 2, 3, 4, 5, 6, 7, 8]));
        Assert.Null(GdiPng.PngToDib(Array.Empty<byte>()));
    }

    [Fact]
    public void StripBmpFileHeader_按bfOffBits剥离_非法输入返回null()
    {
        var bmp = new byte[30];
        bmp[0] = (byte)'B'; bmp[1] = (byte)'M';
        BitConverter.GetBytes(14u).CopyTo(bmp, 10); // bfOffBits=14（无调色板）
        var dib = GdiPng.StripBmpFileHeader(bmp);
        Assert.NotNull(dib);
        Assert.Equal(16, dib!.Length);

        Assert.Null(GdiPng.StripBmpFileHeader(null));
        Assert.Null(GdiPng.StripBmpFileHeader([0, 1, 2]));
        Assert.Null(GdiPng.StripBmpFileHeader(new byte[] { (byte)'X', (byte)'M', 0, 0, 0, 0, 0, 0, 0, 0, 14, 0, 0, 0 }));
        var badOffset = new byte[20];
        badOffset[0] = (byte)'B'; badOffset[1] = (byte)'M';
        BitConverter.GetBytes(20u).CopyTo(badOffset, 10); // offset == length
        Assert.Null(GdiPng.StripBmpFileHeader(badOffset));
    }
}