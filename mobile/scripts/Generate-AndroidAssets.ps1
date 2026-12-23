# Generates Android launcher icons and splash screens from Dungeon Descent artwork
# using Windows .NET System.Drawing (no native npm image packages required).
$ErrorActionPreference = "Stop"
Add-Type -AssemblyName System.Drawing

$mobileDir = Split-Path -Parent $PSScriptRoot
$repoRoot = Split-Path -Parent $mobileDir
$resDir = Join-Path $mobileDir "android\app\src\main\res"
$iconSrcPath = Join-Path $mobileDir "assets\app_icon.png"
if (!(Test-Path $iconSrcPath)) {
  $iconSrcPath = Join-Path $repoRoot "assets\images\window_icon.png"
}
$splashSrcPath = Join-Path $repoRoot "assets\images\startscreen.jpg"

$bgColor = [System.Drawing.Color]::FromArgb(255, 10, 15, 22) # #0a0f16

function Save-ResizedIcon {
  param(
    [System.Drawing.Image]$Src,
    [string]$OutPath,
    [int]$Size,
    [double]$PaddingRatio = 0.0,
    [switch]$RoundMask
  )
  $bmp = New-Object System.Drawing.Bitmap($Size, $Size, [System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
  $g = [System.Drawing.Graphics]::FromImage($bmp)
  $g.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::HighQuality
  $g.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
  $g.PixelOffsetMode = [System.Drawing.Drawing2D.PixelOffsetMode]::HighQuality

  if ($RoundMask) {
    $g.Clear([System.Drawing.Color]::Transparent)
    $path = New-Object System.Drawing.Drawing2D.GraphicsPath
    $path.AddEllipse(0, 0, $Size, $Size)
    $g.SetClip($path)
    $g.Clear($bgColor)
  } elseif ($PaddingRatio -gt 0) {
    $g.Clear([System.Drawing.Color]::Transparent)
  } else {
    $g.Clear($bgColor)
  }

  $pad = [int][Math]::Round($Size * $PaddingRatio)
  $drawSize = $Size - ($pad * 2)
  $g.DrawImage($Src, $pad, $pad, $drawSize, $drawSize)

  $g.Dispose()
  $dir = Split-Path -Parent $OutPath
  if (!(Test-Path $dir)) { New-Item -ItemType Directory -Path $dir -Force | Out-Null }
  $bmp.Save($OutPath, [System.Drawing.Imaging.ImageFormat]::Png)
  $bmp.Dispose()
}

function Save-CenterCropSplash {
  param(
    [System.Drawing.Image]$Src,
    [string]$OutPath,
    [int]$Width,
    [int]$Height
  )
  $bmp = New-Object System.Drawing.Bitmap($Width, $Height, [System.Drawing.Imaging.PixelFormat]::Format24bppRgb)
  $g = [System.Drawing.Graphics]::FromImage($bmp)
  $g.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::HighQuality
  $g.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
  $g.PixelOffsetMode = [System.Drawing.Drawing2D.PixelOffsetMode]::HighQuality
  $g.Clear($bgColor)

  $srcRatio = $Src.Width / [double]$Src.Height
  $dstRatio = $Width / [double]$Height
  if ($srcRatio -gt $dstRatio) {
    $cropH = $Src.Height
    $cropW = [int][Math]::Round($cropH * $dstRatio)
    $cropX = [int][Math]::Floor(($Src.Width - $cropW) / 2.0)
    $cropY = 0
  } else {
    $cropW = $Src.Width
    $cropH = [int][Math]::Round($cropW / $dstRatio)
    $cropX = 0
    $cropY = [int][Math]::Floor(($Src.Height - $cropH) / 2.0)
  }

  $srcRect = New-Object System.Drawing.Rectangle($cropX, $cropY, $cropW, $cropH)
  $dstRect = New-Object System.Drawing.Rectangle(0, 0, $Width, $Height)
  $g.DrawImage($Src, $dstRect, $srcRect, [System.Drawing.GraphicsUnit]::Pixel)

  $g.Dispose()
  $dir = Split-Path -Parent $OutPath
  if (!(Test-Path $dir)) { New-Item -ItemType Directory -Path $dir -Force | Out-Null }
  $bmp.Save($OutPath, [System.Drawing.Imaging.ImageFormat]::Png)
  $bmp.Dispose()
}

$iconImg = [System.Drawing.Image]::FromFile($iconSrcPath)
try {
  $densities = @(
    @{ Name = "mdpi";    Launcher = 48;  Foreground = 108 },
    @{ Name = "hdpi";    Launcher = 72;  Foreground = 162 },
    @{ Name = "xhdpi";   Launcher = 96;  Foreground = 216 },
    @{ Name = "xxhdpi";  Launcher = 144; Foreground = 324 },
    @{ Name = "xxxhdpi"; Launcher = 192; Foreground = 432 }
  )
  foreach ($d in $densities) {
    $dir = Join-Path $resDir "mipmap-$($d.Name)"
    Save-ResizedIcon -Src $iconImg -OutPath (Join-Path $dir "ic_launcher.png") -Size $d.Launcher
    Save-ResizedIcon -Src $iconImg -OutPath (Join-Path $dir "ic_launcher_round.png") -Size $d.Launcher -RoundMask
    # Adaptive icon safe zone is ~66% centered
    Save-ResizedIcon -Src $iconImg -OutPath (Join-Path $dir "ic_launcher_foreground.png") -Size $d.Foreground -PaddingRatio 0.14
  }
  # High-resolution splash screen emblem for Android 12+ Theme.SplashScreen (windowSplashScreenAnimatedIcon)
  Save-ResizedIcon -Src $iconImg -OutPath (Join-Path $resDir "drawable-xxxhdpi\splash_icon.png") -Size 576 -PaddingRatio 0.16 -RoundMask
  Save-ResizedIcon -Src $iconImg -OutPath (Join-Path $resDir "drawable\splash_icon.png") -Size 288 -PaddingRatio 0.16 -RoundMask
} finally {
  $iconImg.Dispose()
}

$splashImg = [System.Drawing.Image]::FromFile($splashSrcPath)
try {
  $splashes = @(
    @{ Dir = "drawable";           W = 480;  H = 800  },
    @{ Dir = "drawable-port-mdpi";    W = 320;  H = 480  },
    @{ Dir = "drawable-port-hdpi";    W = 480;  H = 800  },
    @{ Dir = "drawable-port-xhdpi";   W = 720;  H = 1280 },
    @{ Dir = "drawable-port-xxhdpi";  W = 960;  H = 1600 },
    @{ Dir = "drawable-port-xxxhdpi"; W = 1280; H = 1920 },
    @{ Dir = "drawable-land-mdpi";    W = 480;  H = 320  },
    @{ Dir = "drawable-land-hdpi";    W = 800;  H = 480  },
    @{ Dir = "drawable-land-xhdpi";   W = 1280; H = 720  },
    @{ Dir = "drawable-land-xxhdpi";  W = 1600; H = 960  },
    @{ Dir = "drawable-land-xxxhdpi"; W = 1920; H = 1280 }
  )
  foreach ($s in $splashes) {
    $out = Join-Path (Join-Path $resDir $s.Dir) "splash.png"
    Save-CenterCropSplash -Src $splashImg -OutPath $out -Width $s.W -Height $s.H
  }
} finally {
  $splashImg.Dispose()
}

Write-Output "Generated Android launcher icons (5 densities) and splash screens (11 densities)."
