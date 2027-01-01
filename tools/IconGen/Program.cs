using System.Globalization;
using System.IO;
using System.Windows;
using System.Windows.Media;
using System.Windows.Media.Imaging;

// Aufruf: dotnet run --project tools/IconGen -- <Projektordner> [Übersichtsblatt.png]
var root = Path.GetFullPath(args.Length > 0 ? args[0] : ".");
var assets = Path.Combine(root, "src", "res");
var docs = Path.Combine(root, "docs");
Directory.CreateDirectory(assets);
Directory.CreateDirectory(docs);

int[] sizes = [256, 128, 64, 48, 32, 24, 16];
var active = sizes.Select(s => Render(s, s, dc => DrawIcon(dc, s, paused: false))).ToList();
var paused = sizes.Select(s => Render(s, s, dc => DrawIcon(dc, s, paused: true))).ToList();

WriteIco(Path.Combine(assets, "app.ico"), active);
WriteIco(Path.Combine(assets, "paused.ico"), paused);
var banner = Render(1280, 320, DrawBanner);
WritePng(Path.Combine(docs, "banner.png"), banner);

if (args.Length > 1)
{
    var sheetPath = Path.GetFullPath(args[1]);
    Directory.CreateDirectory(Path.GetDirectoryName(sheetPath)!);
    WritePng(sheetPath, Render(1280, 660, dc =>
    {
        dc.DrawRectangle(Rgb(0x80, 0x80, 0x80), null, new Rect(0, 0, 1280, 660));
        dc.DrawImage(banner, new Rect(0, 0, 1280, 320));
        double x = 20;
        foreach (var image in active.Concat(paused))
        {
            if (x + image.PixelWidth > 1260) x = 20;
            var top = paused.Contains(image) ? 500 : 340;
            if (image.PixelWidth <= 128) dc.DrawImage(image, new Rect(x, top, image.PixelWidth, image.PixelHeight));
            if (image.PixelWidth <= 128) x += image.PixelWidth + 20;
            if (image.PixelWidth == 16) x = 20;
        }
    }));
}
Console.WriteLine($"Geschrieben: {assets}, {docs}");

static void DrawIcon(DrawingContext dc, double size, bool paused)
{
    dc.PushTransform(new ScaleTransform(size / 256, size / 256));

    dc.DrawRoundedRectangle(Rgb(0x22, 0x25, 0x2B), null, new Rect(4, 4, 248, 248), 56, 56);

    var bar = paused ? Rgb(0x8A, 0x90, 0x9C) : Rgb(0x2E, 0xC4, 0xB6);
    var lid = paused ? Rgb(0xC3, 0xC8, 0xD2) : Rgb(0xFF, 0x9F, 0x43);

    // Deckel mit Knauf, darunter drei Pegelbalken, die nicht darüber hinauskommen.
    dc.DrawRoundedRectangle(lid, null, new Rect(36, 64, 184, 32), 16, 16);
    dc.DrawRoundedRectangle(lid, null, new Rect(104, 36, 48, 40), 14, 14);
    dc.DrawRoundedRectangle(bar, null, new Rect(48, 150, 44, 66), 14, 14);
    dc.DrawRoundedRectangle(bar, null, new Rect(106, 112, 44, 104), 14, 14);
    dc.DrawRoundedRectangle(bar, null, new Rect(164, 132, 44, 84), 14, 14);

    dc.Pop();
}

static void DrawBanner(DrawingContext dc)
{
    dc.DrawRectangle(Rgb(0x17, 0x19, 0x1D), null, new Rect(0, 0, 1280, 320));

    // Pegelbalken rechts, alle unter der Limit-Linie abgeschnitten.
    double[] levels = [70, 120, 96, 170, 150, 170, 108, 170, 132, 82, 146, 60];
    for (var i = 0; i < levels.Length; i++)
    {
        var brush = levels[i] >= 170 ? Rgb(0xFF, 0x9F, 0x43) : Rgb(0x2E, 0xC4, 0xB6);
        dc.DrawRoundedRectangle(brush, null, new Rect(790 + i * 36, 250 - levels[i], 22, levels[i]), 8, 8);
    }
    dc.DrawRoundedRectangle(Rgb(0xF2, 0xF4, 0xF8), null, new Rect(776, 64, 448, 8), 4, 4);

    dc.PushTransform(new TranslateTransform(72, 80));
    DrawIcon(dc, 160, paused: false);
    dc.Pop();

    dc.DrawText(Text("Hushlid", 100, FontWeights.Bold, Rgb(0xF2, 0xF4, 0xF8)), new Point(264, 80));
    dc.DrawText(Text("Put a lid on your volume", 34, FontWeights.Normal, Rgb(0x9A, 0xA3, 0xB2)), new Point(270, 206));
    dc.DrawText(Text("2 MB RAM  ·  under 0.5 % of one CPU core", 26, FontWeights.SemiBold, Rgb(0x2E, 0xC4, 0xB6)), new Point(270, 258));
}

static FormattedText Text(string text, double size, FontWeight weight, Brush brush) => new(
    text, CultureInfo.InvariantCulture, FlowDirection.LeftToRight,
    new Typeface(new FontFamily("Segoe UI"), FontStyles.Normal, weight, FontStretches.Normal), size, brush, 1.0);

static SolidColorBrush Rgb(byte r, byte g, byte b) => new(Color.FromRgb(r, g, b));

static BitmapSource Render(int width, int height, Action<DrawingContext> draw)
{
    var visual = new DrawingVisual();
    using (var dc = visual.RenderOpen()) draw(dc);
    var bitmap = new RenderTargetBitmap(width, height, 96, 96, PixelFormats.Pbgra32);
    bitmap.Render(visual);
    return bitmap;
}

static byte[] Png(BitmapSource image)
{
    var encoder = new PngBitmapEncoder();
    encoder.Frames.Add(BitmapFrame.Create(image));
    using var stream = new MemoryStream();
    encoder.Save(stream);
    return stream.ToArray();
}

static void WritePng(string path, BitmapSource image) => File.WriteAllBytes(path, Png(image));

// Kleine Größen als klassisches Bitmap (von allen Windows-Teilen lesbar), 256 px als PNG.
static byte[] Dib(BitmapSource image)
{
    var size = image.PixelWidth;
    var pixels = new byte[size * size * 4];
    new FormatConvertedBitmap(image, PixelFormats.Bgra32, null, 0).CopyPixels(pixels, size * 4, 0);

    using var stream = new MemoryStream();
    using var w = new BinaryWriter(stream);
    w.Write(40); w.Write(size); w.Write(size * 2);
    w.Write((short)1); w.Write((short)32);
    w.Write(new byte[24]);
    for (var y = size - 1; y >= 0; y--) w.Write(pixels, y * size * 4, size * 4);
    w.Write(new byte[(size + 31) / 32 * 4 * size]);   // leere AND-Maske, Alpha steckt in den Pixeln
    w.Flush();
    return stream.ToArray();
}

static void WriteIco(string path, IReadOnlyList<BitmapSource> images)
{
    var data = images.Select(i => i.PixelWidth >= 256 ? Png(i) : Dib(i)).ToList();
    using var w = new BinaryWriter(File.Create(path));
    w.Write((short)0); w.Write((short)1); w.Write((short)images.Count);
    var offset = 6 + 16 * images.Count;
    for (var i = 0; i < images.Count; i++)
    {
        var size = images[i].PixelWidth;
        w.Write((byte)(size >= 256 ? 0 : size)); w.Write((byte)(size >= 256 ? 0 : size));
        w.Write((byte)0); w.Write((byte)0);
        w.Write((short)1); w.Write((short)32);
        w.Write(data[i].Length); w.Write(offset);
        offset += data[i].Length;
    }
    foreach (var block in data) w.Write(block);
}
