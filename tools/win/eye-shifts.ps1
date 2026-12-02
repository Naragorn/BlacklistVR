# Where patches of the left eye's picture lie in the right eye's, for a picture
# with the two eyes side by side (a capture of the emulated headset,
# chasm\captures\<name>.png):
#
#   tools\win\eye-shifts.ps1 -Picture gun-drawn.png
#
# A grid of patches over the left half; for each the horizontal shift that fits
# it best onto the right half (the correlation of the grey values, every second
# pixel). One line a patch: x;y;shift;fit;contrast - the patch's middle and the
# shift in pixels of a picture 960 wide an eye (how much further RIGHT it lies
# in the left eye's picture), the fit from -1 to 1, and the spread of the
# patch's own grey values (a plain patch fits anywhere).
# What the numbers say is decided in tools\blvr_eyes.py.
param([Parameter(Mandatory = $true)][string]$Picture)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
Add-Type -ReferencedAssemblies System.Drawing @'
using System;
using System.Drawing;
using System.Drawing.Imaging;
using System.Globalization;
using System.Runtime.InteropServices;
using System.Text;
public static class EyeShifts {
	static byte[] Grey(string path, out int width, out int height) {
		using (var image = new Bitmap(path)) {
			width = image.Width; height = image.Height;
			var data = image.LockBits(new Rectangle(0, 0, width, height), ImageLockMode.ReadOnly, PixelFormat.Format24bppRgb);
			var raw = new byte[data.Stride * height];
			Marshal.Copy(data.Scan0, raw, 0, raw.Length);
			image.UnlockBits(data);
			var grey = new byte[width * height];
			for (int y = 0; y < height; ++y)
				for (int x = 0; x < width; ++x) {
					int i = y * data.Stride + x * 3;
					grey[y * width + x] = (byte)((raw[i] + 2 * raw[i + 1] + raw[i + 2]) / 4);
				}
			return grey;
		}
	}
	public static string Measure(string path) {
		int width, height;
		var grey = Grey(path, out width, out height);
		int eye = width / 2, size = eye / 10;
		var text = new StringBuilder();
		text.AppendFormat("picture {0}x{1}\n", width, height);
		for (int row = 1; row <= 7; ++row)
			for (int column = 1; column <= 9; ++column) {
				int x0 = column * eye / 10 - size / 2, y0 = row * height / 8 - size / 2;
				if (y0 < 0 || y0 + size > height) continue;
				double n = 0, sum = 0, squares = 0;
				for (int y = y0; y < y0 + size; y += 2)
					for (int x = x0; x < x0 + size; x += 2) { double v = grey[y * width + x]; sum += v; squares += v * v; ++n; }
				double mean = sum / n, spread = Math.Sqrt(Math.Max(0.0, squares / n - mean * mean));
				double best = -2; int bestShift = 0;
				for (int s = -eye / 10; s <= eye * 35 / 100; ++s) {
					if (x0 - s < 0 || x0 - s + size > eye) continue;
					double rSum = 0, rSquares = 0, cross = 0;
					for (int y = y0; y < y0 + size; y += 2)
						for (int x = x0; x < x0 + size; x += 2) {
							double l = grey[y * width + x], r = grey[y * width + eye + x - s];
							rSum += r; rSquares += r * r; cross += l * r;
						}
					double rMean = rSum / n, rSpread = Math.Sqrt(Math.Max(0.0, rSquares / n - rMean * rMean));
					double fit = spread > 0 && rSpread > 0 ? (cross / n - mean * rMean) / (spread * rSpread) : 0;
					if (fit > best) { best = fit; bestShift = s; }
				}
				text.AppendFormat(CultureInfo.InvariantCulture, "{0};{1};{2:0.0};{3:0.000};{4:0.0}\n", (x0 + size / 2) * 960 / eye,
					(y0 + size / 2) * 960 / eye, bestShift * 960.0 / eye, best, spread);
			}
		return text.ToString();
	}
}
'@
[EyeShifts]::Measure((Resolve-Path $Picture).Path)
