namespace GCWorkbench.UI;

internal static class ToolPages
{
    internal static DialogSpec Initial(bool missingDependencies) => missingDependencies ? Dependencies() : Submission();

    internal static DialogSpec Submission() => new()
    {
        Title = "Submit mission", PrimaryAction = "Submit", SecondaryAction = "",
        Items = [new("Source", "", "GC Missions Dev folder"), new("Destination", "", "GC Missions / dev")]
    };

    internal static DialogSpec Dependencies() => new()
    {
        Title = "External dependencies", PrimaryAction = "Install", SecondaryAction = "",
        Items = [new("GC Workbench Tools", "", "Checking..."), new("Git for Windows", "", "Checking...")]
    };

    internal static bool DependencyMissing(StatusItem item) =>
        item.Status.StartsWith("Not installed", StringComparison.OrdinalIgnoreCase) ||
        item.Status.StartsWith("Installation incomplete", StringComparison.OrdinalIgnoreCase) ||
        item.Status == "Git Credential Manager missing";

    internal static string? DependencyNotice(DialogSpec page)
    {
        bool missing = page.Items.Any(DependencyMissing);
        bool updates = page.Items.Any(item => item.Status is "Update available" or "Update or repair available");
        return (missing, updates) switch
        {
            (true, true) => "External dependencies missing or outdated",
            (true, false) => "External dependencies not found",
            (false, true) => "External dependency updates available",
            _ => null
        };
    }

    internal static DialogSpec GitHub() => new()
    {
        Title = "GitHub", PrimaryAction = "Sign in on GitHub", SecondaryAction = "",
        Items = [new("Connection", "", "Checking…")]
    };

    internal static DialogSpec Updates(string status = "Checking...") => Examples.Updates() with
    {
        SecondaryAction = "",
        Fields = Examples.Updates().Fields.Select(field => field with { Checked = false, Enabled = false, Help = status }).ToList()
    };

    internal static IEnumerable<(string Name, DialogSpec Spec)> All()
    {
        yield return ("updates", Updates());
        yield return ("github", GitHub());
        yield return ("dependencies", Dependencies());
        yield return ("submission", Submission());
    }

    internal static string Action(string title) => title switch
    {
        "Submit mission" => "submit", "Update mods" => "update", "External dependencies" => "install",
        _ => throw new ArgumentException("Unknown tool page.")
    };

    // Contract with GC_ToolsPlugin: 100 + the selected mod bits (1, 2, 4, 8, 16).
    internal static int ModMask(Dictionary<string, object> values) =>
        new[] { "lobby", "core", "units", "missions", "workshop" }.Select((id, index) => values.TryGetValue(id, out var selected) && selected is true ? 1 << index : 0).Sum();
}
