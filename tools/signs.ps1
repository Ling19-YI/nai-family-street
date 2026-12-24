# 站牌与展签图集，按行从上到下排版，Windows 自带字体。
Add-Type -AssemblyName System.Drawing
$items=@(
 @('奶家人街区   /   NAI STREET','#10615C','#FFF6D9'),
 @('18 路   奶家人街区站   BUS','#08665F','#FFF9DF'),
 @('18  奶家人街区 → 滨海公园','#142F3A','#FFCB52'),
 @('01   小奶娃   LITTLE NAIWA','#FFCB55','#253847'),
 @('02    奶 蛋     NAIDAN','#FF7953','#FFF9E3'),
 @('03    奶 娃     NAIWA','#2F9286','#FFF7D8'),
 @('米 香 茶 室   /   TEA HOUSE','#A23923','#FFF3CD'),
 @('南 岸 书 店    /    BOOKS','#16505C','#FFF5CD'),
 @('巴 士 站     BUS    18','#F7CA53','#19364B'),
 @('06:10 - 22:30   每10分钟','#F2ECD9','#144853'),
 @('18    城 市 公 交     CITY BUS','#117065','#FFF1C4'),
 @('展 厅 入 口    ↑    GALLERY','#0C504E','#FFF8DE'))
$map=New-Object System.Drawing.Bitmap 768,($items.Count*128)
$graphics=[Drawing.Graphics]::FromImage($map)
$graphics.TextRenderingHint='AntiAliasGridFit'
$font=New-Object Drawing.Font 'Microsoft YaHei',50,([Drawing.FontStyle]::Bold),([Drawing.GraphicsUnit]::Pixel)
$format=New-Object Drawing.StringFormat
$format.FormatFlags='NoWrap'
$format.Alignment='Center'
$format.LineAlignment='Center'
$i=0
foreach($item in $items){
 $bg=New-Object Drawing.SolidBrush ([Drawing.ColorTranslator]::FromHtml($item[1]))
 $ink=New-Object Drawing.SolidBrush ([Drawing.ColorTranslator]::FromHtml($item[2]))
 $rect=New-Object Drawing.RectangleF 0,($i*128),768,128
 $graphics.FillRectangle($bg,$rect)
 $graphics.DrawString($item[0],$font,$ink,$rect,$format)
 $bg.Dispose()
 $ink.Dispose()
 $i++
}
$graphics.Dispose()
$stream=[IO.File]::Create((Join-Path $PSScriptRoot '../assets/textures/signs.ppm'))
$writer=New-Object IO.BinaryWriter $stream
$writer.Write([Text.Encoding]::ASCII.GetBytes("P6`n768 $($map.Height)`n255`n"))
for($y=0;$y -lt $map.Height;$y++){
 for($x=0;$x -lt 768;$x++){
  $pixel=$map.GetPixel($x,$y)
  $writer.Write($pixel.R)
  $writer.Write($pixel.G)
  $writer.Write($pixel.B)
 }
}
$writer.Dispose()
$map.Dispose()
