# Mide la memoria de un programa abierto, sumando todos sus procesos.
# Usa el conjunto de trabajo privado: lo que muestra el Administrador de tareas.
#   medir-memoria.bat              mide DOCText Plus
#   medir-memoria.bat DOCText      mide DOCText
param([string]$Nombre = 'DOCTextPlus', [int]$Espera = 60)
$ErrorActionPreference = 'Stop'

function Get-Arbol {
    $todos = Get-CimInstance Win32_Process | Select-Object ProcessId, ParentProcessId, Name, CreationDate
    $dentro = @{}
    foreach ($p in $todos) { if ($p.Name -ieq "$Nombre.exe") { $dentro[[int]$p.ProcessId] = $p } }
    do {
        $cambio = $false
        foreach ($p in $todos) {
            $padre = $dentro[[int]$p.ParentProcessId]
            if (-not $dentro.ContainsKey([int]$p.ProcessId) -and $padre -and $p.CreationDate -ge $padre.CreationDate) {
                $dentro[[int]$p.ProcessId] = $p
                $cambio = $true
            }
        }
    } while ($cambio)
    return $dentro
}

if ((Get-Arbol).Count -eq 0) { Write-Host "No hay ningun programa abierto que se llame $Nombre."; exit 1 }
if ($Espera -gt 0) { Write-Host "Esperando $Espera segundos. No toques el programa..."; Start-Sleep -Seconds $Espera }

$suma = 0.0
foreach ($vuelta in 1..3) {
    $arbol = Get-Arbol
    if ($arbol.Count -eq 0) { Write-Host 'El programa se ha cerrado durante la medida.'; exit 1 }
    $total = 0.0
    $filas = Get-CimInstance Win32_PerfFormattedData_PerfProc_Process | Where-Object { $_.Name -ne '_Total' -and $arbol.ContainsKey([int]$_.IDProcess) }
    foreach ($f in $filas) {
        $mb = [double]$f.WorkingSetPrivate / 1e6
        $total += $mb
        if ($vuelta -eq 1) { Write-Host ('  {0,-28} {1,7:N1} MB' -f $f.Name, $mb) }
    }
    Write-Host ('Medida {0}: {1:N1} MB' -f $vuelta, $total)
    $suma += $total
    if ($vuelta -lt 3) { Start-Sleep -Seconds 5 }
}
Write-Host ('MEDIA: {0:N1} MB' -f ($suma / 3))
