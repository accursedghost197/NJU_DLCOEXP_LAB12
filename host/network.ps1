[CmdletBinding()]
param(
    [ValidateSet('Start','Restore','Check','Apply','Undo')]
    [string]$Action = 'Check',
    [int]$Index = 0,
    [guid]$AdapterId = [guid]::Empty
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$state = Join-Path $root '.myos-dhcp'
$target = '192.168.77.1'

function Get-WiredAdapter {
    $cards = @(Get-NetAdapter -Physical | Where-Object {
        $_.MediaType -eq '802.3' -and (!$Index -or $_.ifIndex -eq $Index) -and
        ($AdapterId -eq [guid]::Empty -or [guid]$_.InterfaceGuid -eq $AdapterId)
    })
    if ($cards.Count -ne 1) {
        $cards | Format-Table ifIndex,Name,InterfaceDescription,Status | Out-Host
        throw 'Select one physical Ethernet adapter with -Index <ifIndex>.'
    }
    return $cards[0]
}

function Get-Mode($card) {
    $id = $card.ifIndex
    $dhcp = (Get-NetIPInterface -InterfaceIndex $id -AddressFamily IPv4).Dhcp
    $ips = @(Get-NetIPAddress -AddressFamily IPv4 | Where-Object InterfaceIndex -eq $id)
    $gw = @(Get-NetRoute -AddressFamily IPv4 | Where-Object {
        $_.InterfaceIndex -eq $id -and $_.DestinationPrefix -eq '0.0.0.0/0'
    })
    if ($dhcp -eq 'Enabled' -and !($ips | Where-Object PrefixOrigin -eq 'Manual') -and
        !($gw | Where-Object {
            # Windows also labels leased gateways NetMgmt with a finite lifetime.
            $_.Protocol -ne 'Dhcp' -and !($_.Protocol -eq 'NetMgmt' -and
                $_.ValidLifetime -and $_.ValidLifetime.TotalSeconds -lt [uint32]::MaxValue)
        })) { return 'DHCP' }
    if ($dhcp -eq 'Disabled' -and !$gw.Count -and $ips.Count -eq 1 -and
        $ips[0].IPAddress -eq $target -and $ips[0].PrefixLength -eq 30) { return 'Board' }
    # A temporary netsh address can disappear across link resets. Only
    # reclaim Windows' automatic link-local address for our saved adapter.
    if ($dhcp -eq 'Disabled' -and !$gw.Count -and $ips.Count -eq 1 -and
        $ips[0].PrefixOrigin -eq 'WellKnown' -and $ips[0].PrefixLength -eq 16 -and
        $ips[0].IPAddress -like '169.254.*' -and (Test-Path -LiteralPath $state) -and
        [guid](Get-Content -LiteralPath $state -Raw).Trim() -eq [guid]$card.InterfaceGuid) {
        return 'Recover'
    }
    if ($dhcp -eq 'Disabled' -and !$gw.Count -and !$ips.Count) { return 'Empty' }
    return 'Custom'
}

function Set-WiredAddress($id, $mode) {
    $options = if ($mode -eq 'Board') {
        'source=static',"address=$target/30",'gateway=none'
    } else { 'source=dhcp' }
    & "$env:SystemRoot\System32\netsh.exe" interface ipv4 set address "name=$id" @options store=active
    if ($LASTEXITCODE) { throw "netsh failed ($LASTEXITCODE)" }
}

function Wait-Address($card, $mode) {
    for ($n=0; $n -lt 20; $n++) {
        if ($mode -eq 'DHCP') {
            if ((Get-NetIPInterface -InterfaceIndex $card.ifIndex -AddressFamily IPv4).Dhcp -eq 'Enabled') { return }
        } elseif (Get-NetIPAddress -AddressFamily IPv4 | Where-Object {
            $_.InterfaceIndex -eq $card.ifIndex -and $_.IPAddress -eq $target -and
            $_.PrefixLength -eq 30 -and $_.AddressState -eq 'Preferred'
        }) { return }
        Start-Sleep -Milliseconds 500
    }
    throw "Timed out waiting for $mode."
}

function Invoke-AdminStep($step, $card) {
    $argsLine = "-NoProfile -ExecutionPolicy Bypass -File ""$PSCommandPath"" -Action $step -AdapterId $($card.InterfaceGuid)"
    $p = Start-Process -FilePath "$env:SystemRoot\System32\WindowsPowerShell\v1.0\powershell.exe" -Verb RunAs -WindowStyle Hidden -ArgumentList $argsLine -Wait -PassThru
    if ($p.ExitCode) { throw 'Adapter change failed. Check the cable, DHCP and permissions. Run myos-restore.cmd before retrying.' }
}

function Invoke-Network {
    $saved = Test-Path -LiteralPath $state
    if ($Action -in 'Restore','Undo') {
        if (!$saved) { Write-Host 'No pending DHCP restore. Nothing changed.'; return }
        $savedId = [guid](Get-Content -LiteralPath $state -Raw).Trim()
        if ($savedId -eq [guid]::Empty -or ($AdapterId -ne [guid]::Empty -and $AdapterId -ne $savedId)) {
            throw 'Adapter ID mismatch.'
        }
        $AdapterId = $savedId
    }
    $card = Get-WiredAdapter
    $mode = Get-Mode $card
    Write-Host "$($card.Name) / $($card.InterfaceDescription) / $($card.Status) / $mode"
    if ($Action -eq 'Check') {
        Write-Host "Pending DHCP restore: $saved"
        Get-NetIPAddress -AddressFamily IPv4 | Where-Object InterfaceIndex -eq $card.ifIndex |
            Format-Table IPAddress,PrefixLength,AddressState
        return
    }
    if ($Action -in 'Restore','Undo') {
        if ($mode -eq 'Custom') { throw 'IPv4 settings changed externally. Refusing to overwrite them.' }
        if ($Action -eq 'Undo') {
            if ($mode -ne 'DHCP') { Set-WiredAddress $card.ifIndex 'DHCP' }
            Wait-Address $card 'DHCP'
            return
        }
        if ($mode -ne 'DHCP') {
            if (Get-NetUDPEndpoint | Where-Object { $_.LocalAddress -eq $target -and $_.LocalPort -in 4012,4013 }) {
                throw 'Stop lab12d with Ctrl+C before restoring.'
            }
            Invoke-AdminStep 'Undo' $card
        }
        Wait-Address $card 'DHCP'
        Remove-Item -LiteralPath $state
        Write-Host 'DHCP enabled. Reconnect your normal Ethernet cable to get a lease.'
        return
    }
    if ($card.Status -ne 'Up') { throw 'Connect the board and check Ethernet link first.' }
    if ($mode -notin 'Board','DHCP','Recover') { throw 'Custom IPv4 settings detected. Configure the board link manually.' }
    if (Get-NetIPAddress -AddressFamily IPv4 | Where-Object {
        $_.InterfaceIndex -ne $card.ifIndex -and $_.IPAddress -in $target,'192.168.77.2'
    }) { throw 'Board address conflict on another adapter.' }
    if ($Action -eq 'Apply') {
        if ($mode -notin 'DHCP','Recover' -or !$saved -or [guid](Get-Content -LiteralPath $state -Raw).Trim() -ne [guid]$card.InterfaceGuid) {
            throw 'Adapter state changed. Aborting.'
        }
        try {
            Set-WiredAddress $card.ifIndex 'Board'
            Wait-Address $card 'Board'
        } catch {
            Set-WiredAddress $card.ifIndex 'DHCP'
            throw
        }
        return
    }
    $principal = New-Object Security.Principal.WindowsPrincipal([Security.Principal.WindowsIdentity]::GetCurrent())
    if ($principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
        throw 'Start from a normal user window. Only adapter setup needs elevation.'
    }
    $node = (Get-Command node.exe -CommandType Application).Source
    if ([version]((& $node --version).TrimStart('v')) -lt [version]'22.2') {
        throw 'Node.js 22.2+ required.'
    }
    if ($saved -and ([guid]::Empty -eq [guid]$card.InterfaceGuid -or [guid](Get-Content -LiteralPath $state -Raw).Trim() -ne [guid]$card.InterfaceGuid)) {
        throw 'Run myos-restore.cmd first.'
    }
    if (Get-NetUDPEndpoint | Where-Object { $_.LocalAddress -in '0.0.0.0',$target -and $_.LocalPort -in 4012,4013 }) {
        throw 'UDP 4012 or 4013 already in use. Check for another lab12d.'
    }
    Write-Host 'Use only a trusted direct cable to the FPGA. Ethernet Internet will disconnect. Keep Wi-Fi for Codex.'
    if ((Read-Host 'Type YES to start') -ne 'YES') { Write-Host 'Cancelled.'; return }
    if ($mode -in 'DHCP','Recover') {
        if (!$saved) { New-Item -Path $state -ItemType File -Value ([string]$card.InterfaceGuid) | Out-Null }
        Invoke-AdminStep 'Apply' $card
    }
    Wait-Address $card 'Board'
    Write-Host 'Board: net connect, then net probe. Finish: Ctrl+C, then myos-restore.cmd.'
    Set-Location -LiteralPath $root
    & $node host/lab12d.mjs
    if ($LASTEXITCODE) { throw 'lab12d exited. Run myos-restore.cmd to restore DHCP.' }
}
if ($MyInvocation.InvocationName -ne '.') { Invoke-Network }
