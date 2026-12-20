# Указываем путь к v.h относительно самого скрипта, чтобы он всегда находил файл
$scriptPath = Split-Path -Parent $MyInvocation.MyCommand.Definition
$file = Join-Path $scriptPath "v.h"

if (Test-Path $file) {
    $content = Get-Content $file
    # Ищем число в файле
    if ($content -match '(\d+)') {
        # ВАЖНО: Сначала конвертируем строку в число [int], а потом прибавляем 1
        $n = [int]$matches[0] + 1
        "#define BUILD_NUMBER $n" | Out-File -Encoding ASCII $file
    }
}