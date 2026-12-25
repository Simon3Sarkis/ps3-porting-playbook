# With what is in every Windows 10 and 11, nothing is installed:
#   windows_pdf.ps1 -Pdf FILE.pdf -Out FOLDER [-Width 1240]      every page as a picture, page_01.png ...
#   windows_pdf.ps1 -Read FILE_WITH_NAMES_OF_PICTURES -Out FILE.json      the words that Windows' text recognition reads in each of them
param([string]$Pdf, [string]$Read, [Parameter(Mandatory)][string]$Out, [int]$Width = 1240)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Runtime.WindowsRuntime
[void][Windows.Storage.StorageFile, Windows.Storage, ContentType = WindowsRuntime]
[void][Windows.Data.Pdf.PdfDocument, Windows.Data.Pdf, ContentType = WindowsRuntime]
[void][Windows.Storage.Streams.InMemoryRandomAccessStream, Windows.Storage.Streams, ContentType = WindowsRuntime]
[void][Windows.Graphics.Imaging.BitmapDecoder, Windows.Graphics, ContentType = WindowsRuntime]
[void][Windows.Media.Ocr.OcrEngine, Windows.Foundation, ContentType = WindowsRuntime]
$m = [System.WindowsRuntimeSystemExtensions].GetMethods() | Where-Object { $_.Name -eq 'AsTask' -and $_.GetParameters().Count -eq 1 }
$forValue = ($m | Where-Object { $_.GetParameters()[0].ParameterType.Name -eq 'IAsyncOperation`1' })[0]; $forNothing = ($m | Where-Object { $_.GetParameters()[0].ParameterType.Name -eq 'IAsyncAction' })[0]
function Wait-For($x, [type]$t) { $k = $forValue.MakeGenericMethod($t).Invoke($null, @($x)); [void]$k.Wait(-1); $k.Result }
function Wait-Done($x) { [void]$forNothing.Invoke($null, @($x)).Wait(-1) }
function Open-File([string]$p) { Wait-For ([Windows.Storage.StorageFile]::GetFileFromPathAsync(((Resolve-Path -LiteralPath $p).ProviderPath))) ([Windows.Storage.StorageFile]) }
if ($Pdf) {
  [void](New-Item -ItemType Directory -Force $Out); $d = Wait-For ([Windows.Data.Pdf.PdfDocument]::LoadFromFileAsync((Open-File $Pdf))) ([Windows.Data.Pdf.PdfDocument])
  for ($i = 0; $i -lt $d.PageCount; $i++) {
    $p = $d.GetPage($i); $s = New-Object Windows.Storage.Streams.InMemoryRandomAccessStream; $o = New-Object Windows.Data.Pdf.PdfPageRenderOptions; $o.DestinationWidth = $Width; Wait-Done ($p.RenderToStreamAsync($s, $o))
    $r = [System.IO.WindowsRuntimeStreamExtensions]::AsStreamForRead($s.GetInputStreamAt(0)); $f = [IO.File]::Create((Join-Path $Out ('page_{0:00}.png' -f ($i + 1)))); $r.CopyTo($f); $f.Close(); $p.Dispose()
  }
  "$($d.PageCount) pages"
}
if ($Read) {
  $e = [Windows.Media.Ocr.OcrEngine]::TryCreateFromUserProfileLanguages(); if (-not $e) { throw 'this Windows has no text recognition' }; $all = @{}
  foreach ($n in Get-Content -LiteralPath $Read -Encoding UTF8) {
    $s = Wait-For ((Open-File $n).OpenAsync([Windows.Storage.FileAccessMode]::Read)) ([Windows.Storage.Streams.IRandomAccessStream]); $b = Wait-For ([Windows.Graphics.Imaging.BitmapDecoder]::CreateAsync($s)) ([Windows.Graphics.Imaging.BitmapDecoder])
    $i = Wait-For ($b.GetSoftwareBitmapAsync()) ([Windows.Graphics.Imaging.SoftwareBitmap]); $all[$n] = (Wait-For ($e.RecognizeAsync($i)) ([Windows.Media.Ocr.OcrResult])).Text; $s.Dispose()
  }
  [IO.File]::WriteAllText($Out, ($all | ConvertTo-Json -Compress), (New-Object Text.UTF8Encoding $false))
}
