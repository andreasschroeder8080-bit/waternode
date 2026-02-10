# ═══════════════════════════════════════════════════════════════
# WaterNode V5.0.18 - EC Auto-Convert Fix (PowerShell)
# Windows-kompatibel: Wendet EC-Fixes automatisch an
# ═══════════════════════════════════════════════════════════════

param(
    [string]$InputFile = "src\Network\WebServerPWA.cpp",
    [string]$OutputFile = "src\Network\WebServerPWA.cpp.fixed"
)

Write-Host "╔═══════════════════════════════════════════════════╗" -ForegroundColor Cyan
Write-Host "║   WaterNode V5.0.18 EC Auto-Convert Fix          ║" -ForegroundColor Cyan
Write-Host "╚═══════════════════════════════════════════════════╝" -ForegroundColor Cyan
Write-Host ""

# Check if file exists
if (-not (Test-Path $InputFile)) {
    Write-Host "❌ ERROR: File not found: $InputFile" -ForegroundColor Red
    Write-Host ""
    Write-Host "Usage:" -ForegroundColor Yellow
    Write-Host "  .\apply_ec_fixes.ps1" -ForegroundColor White
    Write-Host "  .\apply_ec_fixes.ps1 -InputFile 'path\to\WebServerPWA.cpp'" -ForegroundColor White
    exit 1
}

Write-Host "📥 Input:  $InputFile" -ForegroundColor White
Write-Host "📤 Output: $OutputFile" -ForegroundColor White
Write-Host ""

# Read file
Write-Host "📖 Reading file..." -ForegroundColor Yellow
$content = Get-Content -Path $InputFile -Raw

# Backup original
$backupFile = "$InputFile.backup"
Copy-Item $InputFile $backupFile
Write-Host "💾 Backup: $backupFile" -ForegroundColor Green

# Fix 1: handlePutSettings()
Write-Host "🔧 Applying Fix 1: handlePutSettings()..." -ForegroundColor Yellow

$oldCode1 = @"
        // Update EC target  
        if (!doc["ec_target"].isNull()) {
            float ecTarget = doc["ec_target"];
            if (ecTarget >= 500 && ecTarget <= 3000) {
                _storage->setECTarget(ecTarget);
                updated = true;
            }
        }
"@

$newCode1 = @"
        // Update EC target  
        if (!doc["ec_target"].isNull()) {
            float ecTarget = doc["ec_target"];
            // Auto-detect units: if < 10, assume mS/cm and convert to µS/cm
            if (ecTarget < 10.0f) {
                ecTarget = ecTarget * 1000.0f;  // mS/cm → µS/cm
            }
            // Now validate in µS/cm range
            if (ecTarget >= 100 && ecTarget <= 5000) {
                _storage->setECTarget(ecTarget);
                Serial.printf("[API] EC target updated: %.0f µS/cm\n", ecTarget);
                updated = true;
            }
        }
"@

if ($content -match [regex]::Escape($oldCode1)) {
    $content = $content -replace [regex]::Escape($oldCode1), $newCode1
    Write-Host "  ✅ Fix 1 applied!" -ForegroundColor Green
} else {
    Write-Host "  ⚠️  Pattern not found (may already be fixed)" -ForegroundColor Yellow
}

# Fix 2: handlePutTargets()
Write-Host "🔧 Applying Fix 2: handlePutTargets()..." -ForegroundColor Yellow

$oldCode2 = @"
        // Update EC target
        if (!doc["ec_target"].isNull()) {
            float ecTarget = doc["ec_target"];
            if (ecTarget >= 500 && ecTarget <= 3000) {
                _storage->setECTarget(ecTarget);
                updated = true;
            }
        }
"@

$newCode2 = @"
        // Update EC target
        if (!doc["ec_target"].isNull()) {
            float ecTarget = doc["ec_target"];
            // Auto-detect units: if < 10, assume mS/cm and convert to µS/cm
            if (ecTarget < 10.0f) {
                ecTarget = ecTarget * 1000.0f;  // mS/cm → µS/cm
            }
            // Now validate in µS/cm range
            if (ecTarget >= 100 && ecTarget <= 5000) {
                _storage->setECTarget(ecTarget);
                Serial.printf("[API] EC target updated: %.0f µS/cm\n", ecTarget);
                updated = true;
            }
        }
"@

if ($content -match [regex]::Escape($oldCode2)) {
    $content = $content -replace [regex]::Escape($oldCode2), $newCode2
    Write-Host "  ✅ Fix 2 applied!" -ForegroundColor Green
} else {
    Write-Host "  ⚠️  Pattern not found (may already be fixed)" -ForegroundColor Yellow
}

# Verify
Write-Host ""
Write-Host "📊 Verification:" -ForegroundColor Yellow
$autoDetectCount = ([regex]::Matches($content, "Auto-detect units")).Count
Write-Host "  - Auto-detect units: $autoDetectCount occurrences" -ForegroundColor White

if ($autoDetectCount -eq 2) {
    Write-Host "  ✅ SUCCESS! Both fixes applied correctly!" -ForegroundColor Green
} elseif ($autoDetectCount -gt 0) {
    Write-Host "  ⚠️  Warning: Found $autoDetectCount occurrences (expected 2)" -ForegroundColor Yellow
} else {
    Write-Host "  ❌ ERROR: No fixes applied!" -ForegroundColor Red
}

# Save output
Write-Host ""
Write-Host "💾 Saving fixed file..." -ForegroundColor Yellow
$content | Set-Content -Path $OutputFile -NoNewline

Write-Host ""
Write-Host "╔═══════════════════════════════════════════════════╗" -ForegroundColor Green
Write-Host "║   ✅ COMPLETE!                                    ║" -ForegroundColor Green
Write-Host "╚═══════════════════════════════════════════════════╝" -ForegroundColor Green
Write-Host ""
Write-Host "📋 Next steps:" -ForegroundColor Yellow
Write-Host "  1. Review: diff $InputFile $OutputFile" -ForegroundColor White
Write-Host "  2. Replace: Copy-Item $OutputFile $InputFile" -ForegroundColor White
Write-Host "  3. Compile: pio run --target upload" -ForegroundColor White
Write-Host ""
