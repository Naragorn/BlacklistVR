# The plugin's dumps (eye-NN-L.bmp, eye-NN-R.bmp, eye-NN-whole-*.bmp, screen-NN.bmp, hud-NN.bmp, hud-NN-alpha.bmp) as PNGs
# no wider than -Width, and each pair side by side (eye-NN-pair.png). Called by
# tools/blvr-run-win.py; Windows has what it needs (System.Drawing).
param(
	[Parameter(Mandatory = $true)][string]$Source,
	[Parameter(Mandatory = $true)][string]$Target,
	[int]$Width = 1280
)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing

function Save-Scaled([string]$from, [string]$to, [int]$maxWidth) {
	$image = [System.Drawing.Image]::FromFile($from)
	try {
		$scale = [Math]::Min(1.0, $maxWidth / $image.Width)
		$w = [Math]::Max(1, [int][Math]::Round($image.Width * $scale))
		$h = [Math]::Max(1, [int][Math]::Round($image.Height * $scale))
		$bitmap = New-Object System.Drawing.Bitmap $w, $h
		$graphics = [System.Drawing.Graphics]::FromImage($bitmap)
		$graphics.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
		$graphics.DrawImage($image, 0, 0, $w, $h)
		$graphics.Dispose()
		$bitmap.Save($to, [System.Drawing.Imaging.ImageFormat]::Png)
		$bitmap.Dispose()
	} finally {
		$image.Dispose()
	}
}

function Save-Pair([string]$left, [string]$right, [string]$to) {
	$a = [System.Drawing.Image]::FromFile($left)
	$b = [System.Drawing.Image]::FromFile($right)
	try {
		$bitmap = New-Object System.Drawing.Bitmap ($a.Width + $b.Width), ([Math]::Max($a.Height, $b.Height))
		$graphics = [System.Drawing.Graphics]::FromImage($bitmap)
		$graphics.DrawImage($a, 0, 0, $a.Width, $a.Height)
		$graphics.DrawImage($b, $a.Width, 0, $b.Width, $b.Height)
		$graphics.Dispose()
		$bitmap.Save($to, [System.Drawing.Imaging.ImageFormat]::Png)
		$bitmap.Dispose()
	} finally {
		$a.Dispose()
		$b.Dispose()
	}
}

foreach ($dump in Get-ChildItem -Path $Source -Filter '*.bmp' | Where-Object Name -match '^(eye|shot|screen|hud)-' | Sort-Object Name) {
	Save-Scaled $dump.FullName (Join-Path $Target ($dump.BaseName + '.png')) $Width
}
foreach ($left in Get-ChildItem -Path $Target -Filter 'eye-*-L.png' | Sort-Object Name) {
	$right = Join-Path $Target ($left.Name -replace '-L\.png$', '-R.png')
	if (Test-Path $right) {
		Save-Pair $left.FullName $right (Join-Path $Target ($left.Name -replace '-L\.png$', '-pair.png'))
	}
}
