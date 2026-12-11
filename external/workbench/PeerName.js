// Workbench has no local player in edit mode. Read only Steam's last in-game
// display name and return it to the requesting editor as one UTF-8 line.
(function () {
    var shell = new ActiveXObject("WScript.Shell");
    var name = shell.RegRead("HKCU\\Software\\Valve\\Steam\\LastGameNameUsed");
    if (typeof name !== "string" || !name || /[\x00-\x1f"\\]/.test(name))
        return;

    var stream = new ActiveXObject("ADODB.Stream");
    stream.Type = 2;
    stream.Charset = "utf-8";
    stream.Open();
    stream.WriteText(name);
    stream.Position = 0;
    stream.Type = 1;
    stream.Position = 3; // Skip the UTF-8 BOM.
    var bytes = stream.Read();
    stream.Position = 0;
    stream.Write(bytes);
    stream.SetEOS();
    stream.SaveToFile(WScript.Arguments.Item(0), 1);
    stream.Close();
})();
