using System.Net;
using SimpleTouch.Core;
using SimpleTouch.Core.Net;
using SimpleTouch.Core.Protocol;

Log.Init(Path.Combine(AppContext.BaseDirectory, "logs", $"lan-probe-{DateTime.Now:yyyyMMdd-HHmmss}.log"));

var pcId = Convert.FromHexString("00112233445566778899aabbccddeeff");
const string pcName = "DESKTOP-X";
const string pairingCode = "AB12CD34";
var book = new LanDeviceBook();
var options = new LanAuthServerOptions(
    pcId,
    pcName,
    () => pairingCode,
    book,
    () => null,
    new LanAuthLimiter());

await using var server = new LanServer(47821, options, IPAddress.Loopback);
server.LinkAuthenticated += link =>
{
    Console.WriteLine($"AUTH mode={(link.Pairing ? "PAIR" : "TOKEN")} device={link.DeviceName} id={link.DeviceId} " +
                      $"tokenIssued={link.IssuedToken is not null}");
    _ = Task.Run(async () =>
    {
        link.Transport.FrameReceived += f => Console.WriteLine($"FRAME {f.Message.GetType().Name} seq={f.Seq}");
        await link.Transport.StartReceivingAsync();
        await link.Transport.SendFrameAsync(ProtocolConsts.MsgType.Pong, 1, BitConverter.GetBytes(123L));
    });
};
server.Start();
Console.WriteLine($"LAN_PROBE_READY port={server.Port} code={pairingCode} pcId={Convert.ToHexString(pcId).ToLowerInvariant()}");
Console.Out.Flush();

var stop = new ManualResetEventSlim();
Console.CancelKeyPress += (_, e) => { e.Cancel = true; stop.Set(); };
stop.Wait();
