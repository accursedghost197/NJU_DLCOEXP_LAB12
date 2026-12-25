# Windows PowerShell 5.1. No network writes, UAC, service or adapter queries.
. (Join-Path $PSScriptRoot '..\network.ps1')
$state = Join-Path $PSScriptRoot ('mock-' + [guid]::NewGuid())
$guid = [guid]::NewGuid()
$card = [pscustomobject]@{ifIndex=3;Name='LAN';InterfaceDescription='mock';InterfaceGuid=$guid;MediaType='802.3';Status='Up'}
$wifi = [pscustomobject]@{ifIndex=4;Name='wifi';InterfaceGuid=[guid]::NewGuid();MediaType='Native 802.11'}
function Get-NetAdapter([switch]$Physical) { $wifi; $card }
function Get-NetIPInterface($InterfaceIndex,$AddressFamily) { @{Dhcp=$script:dhcp} }
function Get-NetIPAddress($AddressFamily) { $script:ip }
function Get-NetRoute($AddressFamily) { $script:route }
function Set-WiredAddress($id,$mode) {
    if ($id -ne 3) { throw 'Wrong adapter' }
    $script:changes += $mode
    if ($mode -eq 'DHCP') {
        $script:dhcp='Enabled'
        $script:ip=$null
        $script:route=$null
    } else {
        $script:dhcp='Disabled'
        $script:route=$null
        $script:ip=[pscustomobject]@{InterfaceIndex=3;IPAddress=$target;PrefixLength=30;PrefixOrigin='Manual';AddressState='Preferred'}
    }
}
function Invoke-AdminStep { throw 'Unexpected elevation' }
function Assert-Mode($expected) {
    if ((Get-Mode $card) -ne $expected) { throw "Expected $expected" }
}
function Expect-Blocked($pattern) {
    try { Invoke-Network } catch { if ($_.Exception.Message -like $pattern) { return }; throw }
    throw "Expected rejection: $pattern"
}
$changes=@()
$dhcp='Enabled'
$ip=[pscustomobject]@{InterfaceIndex=3;IPAddress='172.26.68.70';PrefixLength=17;PrefixOrigin='Dhcp'}
$route=[pscustomobject]@{InterfaceIndex=3;DestinationPrefix='0.0.0.0/0';Protocol='NetMgmt';ValidLifetime=[timespan]::FromMinutes(30)}
try {
    Assert-Mode DHCP
    $route.ValidLifetime=[timespan]::MaxValue
    Assert-Mode Custom
    $route=$null
    $ip=$null
    Assert-Mode DHCP
    $Action='Restore'
    Invoke-Network
    Set-Content -LiteralPath $state -Value $guid -Encoding ascii
    $Action='Apply'
    $AdapterId=$wifi.InterfaceGuid
    Expect-Blocked 'Select one physical*'
    $AdapterId=$guid
    Invoke-Network
    Assert-Mode Board
    $Action='Undo'
    $ip.IPAddress='10.0.0.100'
    Expect-Blocked 'IPv4 settings changed*'
    $ip.IPAddress=$target
    Invoke-Network
    Assert-Mode DHCP
    $Action='Restore'
    $AdapterId=[guid]::Empty
    Invoke-Network
    if ((Test-Path $state) -or ($changes -join ',') -ne 'Board,DHCP') { throw 'Bad restore sequence' }
    $dhcp='Disabled'
    $ip=[pscustomobject]@{InterfaceIndex=3;IPAddress='169.254.81.114';PrefixLength=16;PrefixOrigin='WellKnown'}
    Assert-Mode Custom
    Set-Content -LiteralPath $state -Value $wifi.InterfaceGuid -Encoding ascii
    Assert-Mode Custom
    Set-Content -LiteralPath $state -Value $guid -Encoding ascii
    Assert-Mode Recover
    $ip.PrefixOrigin='Manual'
    Assert-Mode Custom
    $ip.PrefixOrigin='WellKnown'
    $route=[pscustomobject]@{InterfaceIndex=3;DestinationPrefix='0.0.0.0/0'}
    Assert-Mode Custom
    $route=$null
    $Action='Apply'
    Invoke-Network
    Assert-Mode Board
    $Action='Undo'
    Invoke-Network
    Assert-Mode DHCP
    if (($changes -join ',') -ne 'Board,DHCP,Board,DHCP') { throw 'Recovery failed' }
    $changes=@()
    function Wait-Address { throw 'Mock timeout' }
    Set-Content -LiteralPath $state -Value $guid -Encoding ascii
    $Action='Apply'
    Expect-Blocked 'Mock timeout'
    Assert-Mode DHCP
    if (($changes -join ',') -ne 'Board,DHCP') { throw 'Rollback failed' }
    Write-Host 'PASS network: Ethernet, DHCP, static guard, restore, rollback'
} finally {
    if (Test-Path $state) { Remove-Item -LiteralPath $state }
}
