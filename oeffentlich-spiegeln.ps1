<#
Spiegelt den Quellcode der oeffentlichen Ausgabe (seit V1.0) aus C:\OL\OpenLoco-master in
das oeffentliche Repository (Standard: C:\OL\OpenLoco-Multiplayer, Name in
gitlab\oeffentlich-repo.txt).

Gespiegelt wird nur, was zum Bauen gehoert: src, data, cmake, thirdparty, scripts,
distribution und die Projektdateien im Stamm. README.md, CHANGELOG.md, LICENSE und docs\
pflegt das oeffentliche Repository selbst - sie werden hier NICHT ueberschrieben, damit der
Text dort menschlich bleibt und keine internen Unterlagen (MULTIPLAYER-STAND.md, CLAUDE.md,
Namen der Tester) hinausgehen. Der Selbsttest kommt als scripts\selbsttest.ps1 mit.

Danach im Zielordner mit git status pruefen, committen und pushen.
#>
param(
    [string]$Ziel = 'C:\OL\OpenLoco-Multiplayer'
)
$ErrorActionPreference = 'Stop'
$gitlab = $PSScriptRoot
$quelle = Split-Path $gitlab -Parent
New-Item -ItemType Directory -Force $Ziel | Out-Null

foreach ($ordner in @('src', 'data', 'cmake', 'thirdparty', 'scripts', 'distribution')) {
    $von = Join-Path $quelle $ordner
    # /XF *.bak*: alte Sicherungskopien gehoeren nicht ins oeffentliche Repository.
    # /XD: scripts\ hat dort zusaetzlich selbsttest.ps1, das soll /MIR nicht loeschen.
    robocopy $von (Join-Path $Ziel $ordner) /MIR /XF *.bak* selbsttest.ps1 /NFL /NDL /NJH /NJS /NP | Out-Null
    if ($LASTEXITCODE -ge 8) { throw "robocopy $ordner fehlgeschlagen ($LASTEXITCODE)" }
}
foreach ($datei in @('CMakeLists.txt', 'CMakePresets.json', 'vcpkg.json', 'CONTRIBUTORS.md',
        '.clang-format', '.clang-tidy', '.editorconfig', '.gitattributes', '.gitignore')) {
    Copy-Item (Join-Path $quelle $datei) $Ziel -Force
}
Copy-Item (Join-Path $gitlab 'selbsttest.ps1') (Join-Path $Ziel 'scripts\selbsttest.ps1') -Force

# Was nie hinaus darf: interne Unterlagen und Rechte-Dateien der alten Ausgabe.
$verboten = Get-ChildItem $Ziel -Recurse -File -Include 'MULTIPLAYER-STAND.md', 'CLAUDE.md', 'RECHTE.txt', '*.pdb', '*.bak*' |
    Where-Object { $_.FullName -notlike '*\.git\*' }
if ($verboten) { throw "Im oeffentlichen Repository liegt, was nicht hinaus darf: $($verboten.FullName -join ', ')" }

$global:LASTEXITCODE = 0
Write-Host "Quellcode gespiegelt nach $Ziel"
