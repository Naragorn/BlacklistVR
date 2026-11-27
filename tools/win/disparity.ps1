# How far apart a part of the picture lies in the two eyes' dumps of a run:
# the horizontal shift that fits a patch of the left eye's picture best onto the
# right eye's (the sum of absolute differences, grey values).
#
#   tools\win\disparity.ps1 -Left eye-01-L.png -Right eye-01-R.png -X 500 -Y 430 -W 200 -H 380
#
# Prints the shift in pixels of the pictures: how much further RIGHT the patch
# lies in the left eye's picture than in the right eye's. The dumps are each
# eye's own rectangle of the frame, so the frame's zero - a thing infinitely far
# away - is not at shift 0: take a far part of the same pictures as the zero.
# Nearer than that part: a larger shift.
param(
	[Parameter(Mandatory = $true)][string]$Left,
	[Parameter(Mandatory = $true)][string]$Right,
	[Parameter(Mandatory = $true)][int]$X,
	[Parameter(Mandatory = $true)][int]$Y,
	[Parameter(Mandatory = $true)][int]$W,
	[Parameter(Mandatory = $true)][int]$H,
	[int]$From = -300,
	[int]$To = 300,
	# -Vertical: the shift searched is the vertical one - how much LOWER the patch
	# lies in the left eye's picture - at the horizontal shift -Across. For runs
	# with one eye's camera lifted ([Debug] EyeMark): the lifted eye sees things
	# lower.
	[switch]$Vertical,
	[int]$Across = 0
)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
Add-Type -ReferencedAssemblies System.Drawing @'
using System;
using System.Drawing;
using System.Drawing.Imaging;
using System.Runtime.InteropServices;
public static class Disparity {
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
	// The shift s for which left(x, y) fits right(x - s, y) best - or, vertical,
	// right(x - across, y - s).
	public static string Best(string left, string right, int x0, int y0, int w, int h, int from, int to, bool vertical, int across) {
		int lw, lh, rw, rh;
		var l = Grey(left, out lw, out lh);
		var r = Grey(right, out rw, out rh);
		long best = long.MaxValue, second = long.MaxValue; int bestShift = 0;
		for (int s = from; s <= to; ++s) {
			int dx = vertical ? across : s, dy = vertical ? s : 0;
			if (x0 - dx < 0 || x0 - dx + w > rw || x0 + w > lw || y0 - dy < 0 || y0 - dy + h > rh || y0 + h > lh) continue;
			long sum = 0;
			for (int y = y0; y < y0 + h; y += 2)
				for (int x = x0; x < x0 + w; x += 2)
					sum += Math.Abs(l[y * lw + x] - r[(y - dy) * rw + x - dx]);
			if (sum < best) { second = best; best = sum; bestShift = s; } else if (sum < second) { second = sum; }
		}
		return String.Format("shift {0} px (difference {1} a pixel; pictures {2}x{3} and {4}x{5})", bestShift,
			(best * 4.0 / (w * h)).ToString("0.00"), lw, lh, rw, rh);
	}
}
'@
[Disparity]::Best((Resolve-Path $Left).Path, (Resolve-Path $Right).Path, $X, $Y, $W, $H, $From, $To, [bool]$Vertical, $Across)
