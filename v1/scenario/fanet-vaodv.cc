/*
 * CMP625 Project - Velocity-Aware Route Selection in AODV for FANETs
 *
 * FANET scenario: N UAVs moving in a 3D box (Gauss-Markov or Random Waypoint),
 * IEEE 802.11 ad-hoc, AODV routing, UDP CBR flows between random node pairs.
 *
 * VelocityAlpha = 0  -> standard AODV (baseline)
 * VelocityAlpha > 0  -> velocity-aware AODV (RREQ forwarding delay grows with |v_i - v_j|)
 *
 * Metrics (one CSV row per run, appended to --out):
 *   PDR, average end-to-end delay, throughput (FlowMonitor, data flows only)
 *   AODV control packets transmitted (RREQ/RREP/RERR/RREP-ACK, HELLO counted as RREP)
 *   Normalized routing load = control packets / delivered data packets
 *
 * Example:
 *   ./ns3 run "fanet-vaodv --nNodes=30 --alpha=1 --run=1"
 */

#include "ns3/aodv-module.h"
#include "ns3/applications-module.h"
#include "ns3/core-module.h"
#include "ns3/flow-monitor-module.h"
#include "ns3/internet-module.h"
#include "ns3/mobility-module.h"
#include "ns3/network-module.h"
#include "ns3/wifi-module.h"

#include <fstream>
#include <iomanip>
#include <sys/stat.h>

using namespace ns3;

NS_LOG_COMPONENT_DEFINE("FanetVaodv");

namespace
{

const uint16_t AODV_PORT = 654;
const uint16_t DATA_PORT = 9;
const uint8_t UDP_PROTOCOL = 17; // IANA protocol number for UDP

struct ControlCounters
{
    uint64_t rreq{0};
    uint64_t rrep{0};
    uint64_t rerr{0};
    uint64_t rrepAck{0};
    uint64_t bytes{0};
} g_ctrl;

/// Count every AODV control packet handed to the IPv4 layer for transmission.
void
Ipv4TxTrace(Ptr<const Packet> packet, Ptr<Ipv4> /*ipv4*/, uint32_t /*iface*/)
{
    Ptr<Packet> p = packet->Copy();
    Ipv4Header ip;
    if (p->RemoveHeader(ip) == 0 || ip.GetProtocol() != UDP_PROTOCOL)
    {
        return;
    }
    UdpHeader udp;
    p->RemoveHeader(udp);
    if (udp.GetDestinationPort() != AODV_PORT)
    {
        return;
    }
    aodv::TypeHeader type;
    p->RemoveHeader(type);
    if (!type.IsValid())
    {
        return;
    }
    g_ctrl.bytes += packet->GetSize();
    switch (type.Get())
    {
    case aodv::AODVTYPE_RREQ:
        g_ctrl.rreq++;
        break;
    case aodv::AODVTYPE_RREP:
        g_ctrl.rrep++;
        break;
    case aodv::AODVTYPE_RERR:
        g_ctrl.rerr++;
        break;
    case aodv::AODVTYPE_RREP_ACK:
        g_ctrl.rrepAck++;
        break;
    }
}

void
Progress(double step)
{
    std::cerr << "t=" << Simulator::Now().GetSeconds() << " s" << std::endl;
    Simulator::Schedule(Seconds(step), &Progress, step);
}

bool
FileExists(const std::string& name)
{
    struct stat buffer;
    return stat(name.c_str(), &buffer) == 0;
}

} // namespace

int
main(int argc, char* argv[])
{
    // Scenario
    uint32_t nNodes = 30;
    double areaX = 1500.0;
    double areaY = 1500.0;
    double areaZ = 300.0;
    double minSpeed = 10.0;
    double maxSpeed = 30.0;
    std::string mobility = "gm"; // gm = Gauss-Markov, rwp = Random Waypoint
    double range = 500.0;        // radio range [m] (RangePropagationLossModel)
    double simTime = 200.0;
    double trafficStart = 20.0;

    // Traffic
    uint32_t nFlows = 10;
    uint32_t packetSize = 512;
    double packetRate = 4.0; // packets/s per flow

    // Velocity-aware AODV
    double alpha = 0.0;
    double vMax = 30.0;
    double delayUnitMs = 10.0;
    double maxDelayMs = 50.0;
    bool destOnly = false;
    bool hello = true;

    // Run control
    uint32_t run = 1;
    uint32_t seed = 12345;
    std::string out = "results.csv";
    bool pcap = false;
    double progress = 0.0;

    CommandLine cmd(__FILE__);
    cmd.AddValue("nNodes", "Number of UAVs", nNodes);
    cmd.AddValue("areaX", "Area size X [m]", areaX);
    cmd.AddValue("areaY", "Area size Y [m]", areaY);
    cmd.AddValue("areaZ", "Area size Z (altitude) [m]", areaZ);
    cmd.AddValue("minSpeed", "Minimum UAV speed [m/s]", minSpeed);
    cmd.AddValue("maxSpeed", "Maximum UAV speed [m/s]", maxSpeed);
    cmd.AddValue("mobility", "Mobility model: gm (3D Gauss-Markov) or rwp (3D Random Waypoint)",
                 mobility);
    cmd.AddValue("range", "Radio range [m]", range);
    cmd.AddValue("simTime", "Simulation time [s]", simTime);
    cmd.AddValue("trafficStart", "Data traffic start time [s]", trafficStart);
    cmd.AddValue("nFlows", "Number of UDP CBR flows", nFlows);
    cmd.AddValue("packetSize", "Data packet size [bytes]", packetSize);
    cmd.AddValue("packetRate", "Packets per second per flow", packetRate);
    cmd.AddValue("alpha", "Velocity penalty weight alpha (0 = standard AODV)", alpha);
    cmd.AddValue("vMax", "V_max used for normalization [m/s]", vMax);
    cmd.AddValue("delayUnitMs", "RREQ forwarding delay per unit penalty [ms]", delayUnitMs);
    cmd.AddValue("maxDelayMs", "Upper bound of velocity forwarding delay [ms]", maxDelayMs);
    cmd.AddValue("destOnly", "Set AODV DestinationOnly (only destination answers RREQ)", destOnly);
    cmd.AddValue("hello", "Enable AODV HELLO messages", hello);
    cmd.AddValue("run", "Run number (RngRun)", run);
    cmd.AddValue("seed", "RNG seed", seed);
    cmd.AddValue("out", "CSV file to append results to", out);
    cmd.AddValue("pcap", "Write pcap traces", pcap);
    cmd.AddValue("progress", "Print simulation time to stderr every N seconds (0 = off)", progress);
    cmd.Parse(argc, argv);

    NS_ABORT_MSG_IF(nNodes < 2, "Need at least 2 nodes");
    NS_ABORT_MSG_IF(minSpeed > maxSpeed, "minSpeed > maxSpeed");

    RngSeedManager::SetSeed(seed);
    RngSeedManager::SetRun(run);

    NodeContainer nodes;
    nodes.Create(nNodes);

    // ---------------- Mobility (3D) ----------------
    Ptr<RandomBoxPositionAllocator> posAlloc = CreateObject<RandomBoxPositionAllocator>();
    posAlloc->SetAttribute("X", StringValue("ns3::UniformRandomVariable[Min=0|Max=" +
                                            std::to_string(areaX) + "]"));
    posAlloc->SetAttribute("Y", StringValue("ns3::UniformRandomVariable[Min=0|Max=" +
                                            std::to_string(areaY) + "]"));
    posAlloc->SetAttribute("Z", StringValue("ns3::UniformRandomVariable[Min=0|Max=" +
                                            std::to_string(areaZ) + "]"));
    std::string speedRv = "ns3::UniformRandomVariable[Min=" + std::to_string(minSpeed) +
                          "|Max=" + std::to_string(maxSpeed) + "]";

    MobilityHelper mob;
    mob.SetPositionAllocator(posAlloc);
    if (mobility == "gm")
    {
        mob.SetMobilityModel("ns3::GaussMarkovMobilityModel",
                             "Bounds",
                             BoxValue(Box(0, areaX, 0, areaY, 0, areaZ)),
                             "TimeStep",
                             TimeValue(Seconds(0.5)),
                             "Alpha",
                             DoubleValue(0.85),
                             "MeanVelocity",
                             StringValue(speedRv),
                             "MeanDirection",
                             StringValue("ns3::UniformRandomVariable[Min=0|Max=6.283185307]"),
                             "MeanPitch",
                             StringValue("ns3::UniformRandomVariable[Min=-0.05|Max=0.05]"),
                             "NormalVelocity",
                             StringValue("ns3::NormalRandomVariable[Mean=0.0|Variance=0.0|Bound=0.0]"),
                             "NormalDirection",
                             StringValue("ns3::NormalRandomVariable[Mean=0.0|Variance=0.2|Bound=0.4]"),
                             "NormalPitch",
                             StringValue("ns3::NormalRandomVariable[Mean=0.0|Variance=0.02|Bound=0.04]"));
    }
    else if (mobility == "rwp")
    {
        mob.SetMobilityModel("ns3::RandomWaypointMobilityModel",
                             "Speed",
                             StringValue(speedRv),
                             "Pause",
                             StringValue("ns3::ConstantRandomVariable[Constant=0]"),
                             "PositionAllocator",
                             PointerValue(posAlloc));
    }
    else
    {
        NS_ABORT_MSG("Unknown mobility model: " << mobility);
    }
    mob.Install(nodes);

    // ---------------- Wi-Fi ad-hoc ----------------
    WifiHelper wifi;
    wifi.SetStandard(WIFI_STANDARD_80211b);
    wifi.SetRemoteStationManager("ns3::ConstantRateWifiManager",
                                 "DataMode",
                                 StringValue("DsssRate11Mbps"),
                                 "ControlMode",
                                 StringValue("DsssRate1Mbps"));
    YansWifiChannelHelper channel;
    channel.SetPropagationDelay("ns3::ConstantSpeedPropagationDelayModel");
    channel.AddPropagationLoss("ns3::RangePropagationLossModel", "MaxRange", DoubleValue(range));
    YansWifiPhyHelper phy;
    phy.SetChannel(channel.Create());
    WifiMacHelper mac;
    mac.SetType("ns3::AdhocWifiMac");
    NetDeviceContainer devices = wifi.Install(phy, mac, nodes);

    // ---------------- AODV ----------------
    AodvHelper aodv;
    aodv.Set("VelocityAlpha", DoubleValue(alpha));
    aodv.Set("VelocityMax", DoubleValue(vMax));
    aodv.Set("VelocityDelayUnit", TimeValue(MilliSeconds(delayUnitMs)));
    aodv.Set("VelocityMaxDelay", TimeValue(MilliSeconds(maxDelayMs)));
    aodv.Set("DestinationOnly", BooleanValue(destOnly));
    aodv.Set("EnableHello", BooleanValue(hello));

    InternetStackHelper internet;
    internet.SetRoutingHelper(aodv);
    internet.Install(nodes);
    Ipv4AddressHelper address;
    address.SetBase("10.0.0.0", "255.255.0.0");
    Ipv4InterfaceContainer ifaces = address.Assign(devices);

    // ---------------- Traffic: UDP CBR ----------------
    Ptr<UniformRandomVariable> pick = CreateObject<UniformRandomVariable>();
    Ptr<UniformRandomVariable> startJitter = CreateObject<UniformRandomVariable>();
    std::string dataRate = std::to_string(static_cast<uint64_t>(packetRate * packetSize * 8)) + "bps";
    double trafficStop = simTime - 5.0;

    PacketSinkHelper sinkHelper("ns3::UdpSocketFactory",
                                InetSocketAddress(Ipv4Address::GetAny(), DATA_PORT));
    ApplicationContainer sinks = sinkHelper.Install(nodes);
    sinks.Start(Seconds(0.0));
    sinks.Stop(Seconds(simTime));

    for (uint32_t f = 0; f < nFlows; ++f)
    {
        uint32_t s = pick->GetInteger(0, nNodes - 1);
        uint32_t d = pick->GetInteger(0, nNodes - 1);
        while (d == s)
        {
            d = pick->GetInteger(0, nNodes - 1);
        }
        OnOffHelper onoff("ns3::UdpSocketFactory",
                          InetSocketAddress(ifaces.GetAddress(d), DATA_PORT));
        onoff.SetConstantRate(DataRate(dataRate), packetSize);
        ApplicationContainer app = onoff.Install(nodes.Get(s));
        app.Start(Seconds(trafficStart + startJitter->GetValue(0.0, 1.0)));
        app.Stop(Seconds(trafficStop));
    }

    // ---------------- Tracing ----------------
    Config::ConnectWithoutContext("/NodeList/*/$ns3::Ipv4L3Protocol/Tx", MakeCallback(&Ipv4TxTrace));
    if (pcap)
    {
        phy.EnablePcapAll("fanet-vaodv");
    }
    FlowMonitorHelper fmHelper;
    Ptr<FlowMonitor> monitor = fmHelper.InstallAll();

    if (progress > 0)
    {
        Simulator::Schedule(Seconds(progress), &Progress, progress);
    }
    Simulator::Stop(Seconds(simTime));
    Simulator::Run();

    // ---------------- Results ----------------
    monitor->CheckForLostPackets();
    Ptr<Ipv4FlowClassifier> classifier = DynamicCast<Ipv4FlowClassifier>(fmHelper.GetClassifier());
    uint64_t txPackets = 0;
    uint64_t rxPackets = 0;
    uint64_t rxBytes = 0;
    Time delaySum = Seconds(0);
    for (const auto& [id, st] : monitor->GetFlowStats())
    {
        Ipv4FlowClassifier::FiveTuple t = classifier->FindFlow(id);
        if (t.protocol != UDP_PROTOCOL || t.destinationPort != DATA_PORT)
        {
            continue;
        }
        txPackets += st.txPackets;
        rxPackets += st.rxPackets;
        rxBytes += st.rxBytes;
        delaySum += st.delaySum;
    }
    double pdr = txPackets ? 100.0 * rxPackets / txPackets : 0.0;
    double delayMs = rxPackets ? delaySum.GetSeconds() * 1000.0 / rxPackets : 0.0;
    double thrKbps = rxBytes * 8.0 / (trafficStop - trafficStart) / 1000.0;
    uint64_t ctrl = g_ctrl.rreq + g_ctrl.rrep + g_ctrl.rerr + g_ctrl.rrepAck;
    double nrl = rxPackets ? static_cast<double>(ctrl) / rxPackets : 0.0;

    std::cout << std::fixed << std::setprecision(3) << "nNodes=" << nNodes
              << " mobility=" << mobility << " speed=" << minSpeed << "-" << maxSpeed
              << " alpha=" << alpha << " run=" << run << "\n"
              << "  PDR=" << pdr << "%  delay=" << delayMs << " ms  throughput=" << thrKbps
              << " kbps\n"
              << "  control: RREQ=" << g_ctrl.rreq << " RREP=" << g_ctrl.rrep
              << " RERR=" << g_ctrl.rerr << " RREP-ACK=" << g_ctrl.rrepAck << "  NRL=" << nrl
              << std::endl;

    bool newFile = !FileExists(out);
    std::ofstream csv(out, std::ios::app);
    if (newFile)
    {
        csv << "nNodes,mobility,minSpeed,maxSpeed,range,alpha,vMax,delayUnitMs,maxDelayMs,"
               "destOnly,nFlows,packetRate,simTime,seed,run,txPackets,rxPackets,pdr,"
               "delayMs,throughputKbps,rreq,rrep,rerr,rrepAck,ctrlPackets,ctrlBytes,nrl\n";
    }
    csv << nNodes << "," << mobility << "," << minSpeed << "," << maxSpeed << "," << range << ","
        << alpha << "," << vMax << "," << delayUnitMs << "," << maxDelayMs << ","
        << (destOnly ? 1 : 0) << "," << nFlows << "," << packetRate << "," << simTime << ","
        << seed << "," << run << "," << txPackets << "," << rxPackets << "," << pdr << ","
        << delayMs << "," << thrKbps << "," << g_ctrl.rreq << "," << g_ctrl.rrep << ","
        << g_ctrl.rerr << "," << g_ctrl.rrepAck << "," << ctrl << "," << g_ctrl.bytes << ","
        << nrl << "\n";

    Simulator::Destroy();
    return 0;
}
