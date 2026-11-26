using System.Net.Sockets;
using SimpleTouch.Core.Net;

var target = args.Length > 0 ? args[0] : "192.168.98.155";
var code = args.Length > 1 ? args[1] : "P6ZVG5TF";
var deviceId = Convert.FromHexString("11111111111111111111111111111111");
using var tcp = new TcpClient();
try
{
    await tcp.ConnectAsync(target, 47821);
    var result = await LanAuth.ClientHandshakeAsync(
        tcp.GetStream(),
        new LanAuthClientOptions(deviceId, "BusyProbe", null, code, null), CancellationToken.None);
    Console.WriteLine($"UNEXPECTED_SUCCESS pc={result.PcName} tokenIssued={result.TokenIssued}");
}
catch (LanAuthException ex)
{
    Console.WriteLine($"AUTH_ERROR code={ex.Code} message={ex.Message}");
}
