# Converts Montserrat-Bold.ttf into LVGL 9 bitmap fonts (C files) stored in flash.
#
# Why: rendering TrueType at runtime (LVGL Tiny TTF) caches every glyph in RAM, which ran the
# ESP32 out of memory once Bluetooth was running. Pre-rendered fonts live in flash and use no RAM.
#
# Usage (Windows PowerShell, from the project folder):
#   powershell -ExecutionPolicy Bypass -File tools\make_fonts.ps1
#
# Output: src\fonts\font_bold_<size>.c, one per size below. 8 bits per pixel, no kerning.

param(
    [string]$Ttf = "$PSScriptRoot\Montserrat-Bold.ttf",
    [string]$OutDir = "$PSScriptRoot\..\src\fonts"
)

$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName PresentationCore, WindowsBase

# Size in px  ->  characters to include
$ascii = @(32..126) + @(0xB0)  # Printable ASCII + degree sign
$fonts = @(
    @{ Size = 53; Chars = @(48..57) },  # Big RPM number: digits only
    @{ Size = 16; Chars = $ascii },     # ENG/AIR values, trouble code caption, MAP number
    @{ Size = 15; Chars = $ascii },     # Numbers beside the rings
    @{ Size = 14; Chars = $ascii },     # ADV label, pills
    @{ Size = 12; Chars = @(80, 97, 107) },  # "kPa" after the MAP number (only these letters, to save flash)
    @{ Size = 11; Chars = $ascii }      # Units (kPa, V, km/L, L/h)
)

$typeface = New-Object System.Windows.Media.GlyphTypeface([Uri](Resolve-Path $Ttf).Path)

function Render-Glyph([int]$codepoint, [double]$size) {
    $index = 0
    if (-not $typeface.CharacterToGlyphMap.TryGetValue($codepoint, [ref]$index)) { return $null }
    $advance = $typeface.AdvanceWidths[$index] * $size
    $outline = $typeface.GetGlyphOutline($index, $size, $size)  # Origin on the baseline, y pointing down
    $bounds = $outline.Bounds
    if ($bounds.IsEmpty -or $bounds.Width -le 0) {
        return @{ Adv = $advance; W = 0; H = 0; X = 0; Y = 0; Pixels = @() }
    }
    $x0 = [Math]::Floor($bounds.Left); $y0 = [Math]::Floor($bounds.Top)
    $x1 = [Math]::Ceiling($bounds.Right); $y1 = [Math]::Ceiling($bounds.Bottom)
    $w = [int]($x1 - $x0); $h = [int]($y1 - $y0)

    $visual = New-Object System.Windows.Media.DrawingVisual
    $dc = $visual.RenderOpen()
    $dc.PushTransform((New-Object System.Windows.Media.TranslateTransform(-$x0, -$y0)))
    $dc.DrawGeometry([System.Windows.Media.Brushes]::White, $null, $outline)
    $dc.Close()
    $bitmap = New-Object System.Windows.Media.Imaging.RenderTargetBitmap($w, $h, 96, 96, [System.Windows.Media.PixelFormats]::Pbgra32)
    $bitmap.Render($visual)
    $bgra = New-Object byte[] ($w * $h * 4)
    $bitmap.CopyPixels($bgra, $w * 4, 0)
    $alpha = New-Object byte[] ($w * $h)
    for ($i = 0; $i -lt $alpha.Length; $i++) { $alpha[$i] = $bgra[$i * 4 + 3] }

    # LVGL: ofs_x = left edge from the pen position, ofs_y = bottom edge above the baseline
    return @{ Adv = $advance; W = $w; H = $h; X = [int]$x0; Y = [int](-$y1); Pixels = $alpha }
}

foreach ($font in $fonts) {
    $size = $font.Size
    $name = "font_bold_$size"
    $chars = $font.Chars | Sort-Object -Unique

    $bitmapLines = New-Object System.Collections.Generic.List[string]
    $glyphLines = New-Object System.Collections.Generic.List[string]
    $glyphLines.Add('    {.bitmap_index = 0, .adv_w = 0, .box_w = 0, .box_h = 0, .ofs_x = 0, .ofs_y = 0} /* id = 0 reserved */,')
    $bitmapIndex = 0
    $included = @()

    foreach ($c in $chars) {
        $g = Render-Glyph $c $size
        if ($null -eq $g) { continue }
        $included += $c
        $label = if ($c -eq 0x5C) { 'backslash' } elseif ($c -eq 0x2A) { 'asterisk' } else { [char]$c }
        $bitmapLines.Add(("    /* U+{0:X4} ""{1}"" */" -f $c, $label))
        for ($i = 0; $i -lt $g.Pixels.Length; $i += 16) {
            $end = [Math]::Min($i + 16, $g.Pixels.Length) - 1
            $bitmapLines.Add('    ' + (($g.Pixels[$i..$end] | ForEach-Object { '0x{0:x2}' -f $_ }) -join ', ') + ',')
        }
        $glyphLines.Add(('    {{.bitmap_index = {0}, .adv_w = {1}, .box_w = {2}, .box_h = {3}, .ofs_x = {4}, .ofs_y = {5}}},' -f `
            $bitmapIndex, [int][Math]::Round($g.Adv * 16), $g.W, $g.H, $g.X, $g.Y))
        $bitmapIndex += $g.Pixels.Length
    }

    # Group consecutive characters into ranges (one LVGL "cmap" each)
    $cmapLines = New-Object System.Collections.Generic.List[string]
    $glyphId = 1; $i = 0
    while ($i -lt $included.Count) {
        $start = $included[$i]; $length = 1
        while ($i + $length -lt $included.Count -and $included[$i + $length] -eq $start + $length) { $length++ }
        $cmapLines.Add(("    {{.range_start = {0}, .range_length = {1}, .glyph_id_start = {2}, .unicode_list = NULL, .glyph_id_ofs_list = NULL, .list_length = 0, .type = LV_FONT_FMT_TXT_CMAP_FORMAT0_TINY}}," -f $start, $length, $glyphId))
        $glyphId += $length; $i += $length
    }

    $lineHeight = [int][Math]::Ceiling($typeface.Height * $size)
    $baseLine = [int][Math]::Round(($typeface.Height - $typeface.Baseline) * $size)
    $capHeight = [int][Math]::Round($typeface.CapsHeight * $size)
    $xHeight = [int][Math]::Round($typeface.XHeight * $size)

    $c = @"
/* Montserrat Bold $size px, 8 bpp, generated by tools/make_fonts.ps1 from Montserrat-Bold.ttf.
 * Montserrat is licensed under the SIL Open Font License 1.1. Do not edit; re-run the script. */
#include <lvgl.h>

static const uint8_t glyph_bitmap[] = {
$($bitmapLines -join "`n")
};

static const lv_font_fmt_txt_glyph_dsc_t glyph_dsc[] = {
$($glyphLines -join "`n")
};

static const lv_font_fmt_txt_cmap_t cmaps[] = {
$($cmapLines -join "`n")
};

static const lv_font_fmt_txt_dsc_t font_dsc = {
    .glyph_bitmap = glyph_bitmap,
    .glyph_dsc = glyph_dsc,
    .cmaps = cmaps,
    .kern_dsc = NULL,
    .kern_scale = 0,
    .cmap_num = $($cmapLines.Count),
    .bpp = 8,
    .kern_classes = 0,
    .bitmap_format = 0,
};

const lv_font_t $name = {
    .get_glyph_dsc = lv_font_get_glyph_dsc_fmt_txt,
    .get_glyph_bitmap = lv_font_get_bitmap_fmt_txt,
    .line_height = $lineHeight,
    .base_line = $baseLine,
    .cap_height = $capHeight,
    .x_height = $xHeight,
    .subpx = LV_FONT_SUBPX_NONE,
    .underline_position = -1,
    .underline_thickness = 1,
    .static_bitmap = 1,  /* Stored in flash: drawn without any RAM cache */
    .dsc = &font_dsc,
    .fallback = &lv_font_montserrat_14,  /* LV_SYMBOL_* icons */
    .user_data = NULL,
};
"@
    $path = Join-Path $OutDir "$name.c"
    [System.IO.File]::WriteAllText($path, $c.Replace("`r`n", "`n"), (New-Object System.Text.UTF8Encoding $false))
    Write-Host ("{0}: {1} glyphs, {2} bytes of bitmap, line height {3}, baseline {4}" -f $name, $included.Count, $bitmapIndex, $lineHeight, $baseLine)
}
