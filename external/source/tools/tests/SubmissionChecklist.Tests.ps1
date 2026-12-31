$ErrorActionPreference='Stop'
. (Join-Path $PSScriptRoot '../GC-SubmitMission.ps1')
function Assert($value,$message){if(!$value){throw $message}}
$script:edit=$true;$script:form=$null
function Show-GcReview($spec) {
    $script:form=$spec
    $values=@{}
    foreach($field in $spec.Fields){$values[$field.Id]=if($field.Kind -eq 'check'){[bool]$field.Checked}else{[string]$field.Value}}
    if($script:edit){$values.overview='Two new missions';$values.tested0=$true;$values.tested5=$true;$values.reviewer='Check the extraction'}
    @{Action='confirm';Values=$values} | ConvertTo-Json -Depth 8 | ConvertFrom-Json
}
$files=@(@{Status='A';Path='worlds/Example.ent'})
$first=Read-BranchSubmission 'Mission updates' $null $files
$checks=@($script:form.Fields | Where-Object Kind -eq check)
Assert ($checks.Count -eq 6 -and !@($checks | Where-Object Checked).Count) 'New checklist is not six unchecked items'
Assert (($script:form.Fields | Where-Object Id -eq testingRules).Value -match 'Testing-your-mission') 'Testing guide not shown'
Assert (!@($script:form.Fields | Where-Object Id -eq dependencies).Count) 'Dependencies field still shown'
Assert (($script:form.Fields | Where-Object Id -eq title).Label -eq 'Mission name') 'Mission name label missing'
Assert ($first.Body -match '(?m)^- \[x\] Briefing, map, slotting screen$') 'Checked item lost'
Assert ($first.Body -match '(?m)^- \[ \] Setup timers / AO Limits$') 'Unchecked item marked tested'
Assert ($first.Body -match '(?m)^## Comments for the reviewer$' -and $first.Body -match 'Check the extraction') 'Reviewer section missing'
Assert ($first.Body -notmatch '## Dependencies') 'Dependencies section still generated'
$script:edit=$false
$oldBody=$first.Body+"`n`n## Dependencies`nIf this mission is dependent on a pull request to GC units, link it here.`n`nIf this mission is dependent on a mod not currently on the list, put it here."
$migrated=Read-BranchSubmission 'Mission updates' @{body=$oldBody;state='open'} $files
Assert ($migrated.Body -ceq $first.Body) 'Old template dependencies were not removed cleanly'
$repeat=Read-BranchSubmission 'Mission updates' @{body=$first.Body.Replace("`n","`r`n");state='open'} $files
Assert ($repeat.Body -ceq $first.Body) 'Updating request duplicates template or loses values'
Assert (@($script:form.Fields | Where-Object { $_.Kind -eq 'check' -and $_.Checked }).Count -eq 2) 'Prior checkbox selections not restored'
$legacy='Old reviewer instructions and links'
$preserved=Read-BranchSubmission 'Mission updates' @{body=$legacy;state='open'} $files
Assert ($preserved.Body.Contains($legacy)) 'Legacy description lost'
$extra=$first.Body.Replace('## Comments for the reviewer',"Additional testing notes`n`n## Comments for the reviewer")
$preserved=Read-BranchSubmission 'Mission updates' @{body=$extra;state='open'} $files
Assert ($preserved.Body.Contains('Additional testing notes')) 'Custom testing notes lost'
$briefing=@{markdown="<!-- gc-briefings:start -->`n## Briefing tabs`n`nUS Orders`n<!-- gc-briefings:end -->";preview='US Orders'}
$extra+="`n`n## Dependencies`nSee also https://github.com/test/project/pull/24`n`n### Extra mission mods`nNo additions."
$initial=Read-BranchSubmission 'Mission' @{body=$extra;state='open'} $files $null $briefing
Assert ($initial.Body.Contains('### Extra mission mods')) 'Manual mod review dropped'
$briefing.markdown=$briefing.markdown.Replace('US Orders','New orders')
$changed=Read-BranchSubmission 'Mission' @{body=$initial.Body.Replace("`n","`r`n");state='open'} $files $null $briefing
Assert ($changed.Body -ceq $initial.Body.Replace('US Orders','New orders')) 'Refresh changed human notes, testing, or duplicated briefing'
Assert (($script:form.Fields | Where-Object Id -eq briefings).ReadOnly) 'The author preview must be read-only'
$fresh=Read-BranchSubmission 'New work' @{body=$first.Body;merged_at='2026-11-13'} $files
Assert (!($fresh.Body -match '(?m)^- \[x\]')) 'Merged request testing carried into new submission'
Write-Output 'PASS: rules visible, six opt-in checks, GitHub template, JSON response, repeated updates, CRLF, legacy/custom notes, fresh post-merge checklist.'
