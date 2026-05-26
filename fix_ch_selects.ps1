$file = "d:\1002copiacopia2002ok\pro\data_src\index.html"
$html = [System.IO.File]::ReadAllText($file, [System.Text.Encoding]::UTF8)

# Helper: replace a select block with a number input
# Usage: replaceSelect $html $className $min $max $step $default
function ReplaceSelect($content, $cls, $min, $max, $step, $default) {
    $pattern = '(?s)<select class="' + [regex]::Escape($cls) + '">\s*(?:<option[^>]*>[^<]*</option>\s*)*</select>'
    $replacement = "<input type=`"number`" class=`"$cls`" min=`"$min`" max=`"$max`" step=`"$step`" value=`"$default`">"
    return [regex]::Replace($content, $pattern, $replacement)
}

$html = ReplaceSelect $html "ch-temp-auto-min"   10 90 1   40
$html = ReplaceSelect $html "ch-temp-auto-max"   10 90 1   65
$html = ReplaceSelect $html "ch-temp-manual-min" 10 90 1   40
$html = ReplaceSelect $html "ch-temp-manual-max" 10 90 1   65
$html = ReplaceSelect $html "ch-temp-min-c"      10 90 1   45
$html = ReplaceSelect $html "ch-temp-hys-c"      1  20 0.5 3
$html = ReplaceSelect $html "ch-temp-min-duty"   0  100 1  100

[System.IO.File]::WriteAllText($file, $html, [System.Text.Encoding]::UTF8)
Write-Host "Done - replaced all ch selects with number inputs"
