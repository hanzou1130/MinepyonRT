param( [Parameter( Mandatory )][string]$Map )

$file = ''
$symbol = ''
$section = ''
$inText = $false
$textSize = 0
$fileSizes = @{}

$functions = @( switch -Regex -File $Map
{
    '^SECTION=(.*)$' { $section = $Matches[1] }
    '^FILE=(.+?)(\.obj)?\s*$' { $file = Split-Path $Matches[1] -Leaf }
    '^\.text$' { $inText = $true }
    '^\s+[0-9a-f]{8}\s+[0-9a-f]{8}\s+([0-9a-f]+)'
    {
        if ( $inText )
        {
            $textSize = [Convert]::ToInt32( $Matches[1] , 16 )
            $inText = $false
        }
        elseif ( $section -eq '.text' )
        {
            $fileSizes[$file] += [Convert]::ToInt32( $Matches[1] , 16 )
        }
    }
    '^  (\S+)$' { $symbol = $Matches[1] }
    '^\s+[0-9a-f]{8}\s+([0-9a-f]+)\s+func '
    {
        [pscustomobject]@{
            Size = [Convert]::ToInt32( $Matches[1] , 16 )
            Name = $symbol -replace '^_' -replace '\.\d+$'
            File = $file
        }
    }
} )

# Library and assembly modules have no function sizes, so list them per module.
$functions += $fileSizes.Keys | Where-Object { $functions.File -notcontains $_ } |
    ForEach-Object { [pscustomobject]@{ Size = $fileSizes[$_] ; Name = $_ ; File = '(library/asm)' } }

'ROM usage by function (bytes)'
$functions | Sort-Object @{ Expression = 'Size' ; Descending = $true } , Name |
    ForEach-Object { '{0,6}  {1,-44} {2}' -f $_.Size , $_.Name , $_.File }

$sum = ( $functions | Measure-Object Size -Sum ).Sum
'{0,6}  total of {1} entries' -f $sum , $functions.Count
'{0,6}  padding' -f ( $textSize - $sum )
'{0,6}  .text section' -f $textSize
