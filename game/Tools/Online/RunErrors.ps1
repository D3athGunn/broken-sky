
function Split-ErrorLines([object[]]$Lines) {
    $found = @($Lines | Where-Object { ($_ -match 'Error:' -and $_ -notmatch 'LogBrokenSky: Display') -or $_ -match "Couldn't spawn Pawn" -or $_ -match 'Bad or missing property' })
    $offScreen = [bool]($found.Count -and ($Lines | Where-Object { $_ -match 'LogInit: Command Line:.*\s-RenderOffscreen(\s|$)' } | Select-Object -First 1))
    $cursor = @(if ($offScreen) { $found | Where-Object { $_ -match "LogInit: Error: Failed to load cursor '[^']*/UI/Cursors/\w+'\s*$" } })
    [pscustomobject]@{
        Errors = @($found | Where-Object { $cursor -notcontains $_ })
        Cursor = $cursor
        Note   = $(if ($cursor.Count) { " (and $($cursor.Count) times 'Failed to load cursor', off-screen, not counted)" } else { '' })
    }
}
