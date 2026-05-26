$srcDir = "d:\1002copiacopia2002ok\pro\data_src"
$dstDir = "d:\1002copiacopia2002ok\pro\data"
$files = @('index.html','script.js','style.css','i18n.json','inverter_profiles.json')

foreach ($f in $files) {
    $src = "$srcDir\$f"
    $dst = "$dstDir\$f.gz"
    $data = [System.IO.File]::ReadAllBytes($src)
    $ms = [System.IO.MemoryStream]::new()
    $gz = [System.IO.Compression.GZipStream]::new($ms, [System.IO.Compression.CompressionLevel]::Optimal)
    $gz.Write($data, 0, $data.Length)
    $gz.Close()
    [System.IO.File]::WriteAllBytes($dst, $ms.ToArray())
    Write-Host "$f`: $($data.Length) -> $($ms.Length) bytes"
}
Write-Host "Done!"

Set-Location "d:\1002copiacopia2002ok\pro"
platformio run --target uploadfs
