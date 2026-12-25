/*
 * CMP625 Project - Velocity-Aware Route Selection in AODV for FANETs
 *
 * FANET scenario: N UAVs moving in a 3D box (Gauss-Markov or Random Waypoint),
 * IEEE 802.11 ad-hoc, AODV routing, UDP CBR flows between random node pairs.
 *
 * Modes (v2):
 *   A  --destOnly=0 --alpha=0                    standard AODV
 *   B  --destOnly=1 --alpha=0                    AODV + destination-only flag
 *   C  --destOnly=1 --alpha=4 --randomControl=1  B + RREQ delay from the speed of a random node
 *   V  --destOnly=1 --alpha=4                    B + RREQ delay growing with |v_i - v_j|
 *
 * Metrics (one CSV row per run, appended to --out):
 *   PDR, average end-to-end delay, throughput (FlowMonitor, data flows only)
 *   AODV control packets transmitted (RREQ/RREP/RERR/RREP-ACK, HELLO counted as RREP)
 *   Normalized routing load = control packets / delivered data packets
 *   Mean hop count of delivered packets (from the IP TTL)
 *   Route discoveries, RREQ attempts, RREQ timeouts, late RREPs
 *   Velocity delay statistics (--delayLog: histogram)
 *   Lifetime of the source routes of the data flows (--routeLog: one row per route)
 * The measurements only observe the simulation; --traces=0 disables those added in v2.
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

#include <cmath>
#include <fstream>
#include <iomanip>
#include <map>
#include <sstream>
#include <vector>

using namespace ns3;

NS_LOG_COMPONENT_DEFINE("FanetVaodv");

namespace
{

const uint16_t AODV_PORT = 654;
const uint16_t DATA_PORT = 9;
const uint8_t UDP_PROTOCOL = 17; // IANA protocol number for UDP
const uint32_t DEFAULT_TTL = 64; // initial TTL of the data packets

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

// ---------------- v2 measurements ----------------

struct SearchCounters
{
    uint64_t discoveries{0}; // new searches
    uint64_t attempts{0};    // RREQs originated (several per search: expanding ring, retries)
    uint64_t timeouts{0};    // attempts that ended without a route
    uint64_t failures{0};    // searches given up
    uint64_t rreps{0};       // RREPs that answered one of the RREQs of the receiving node
    uint64_t lateRreps{0};   // of these, answers to an attempt older than the latest one
} g_search;

struct HopCounter
{
    uint64_t packets{0};
    uint64_t hops{0};
} g_hops;

struct DelayStats
{
    uint64_t n{0};
    uint64_t capped{0};
    double sum{0};
    double sumSq{0};
    double maxDelayMs{0};
    std::map<uint32_t, uint64_t> histogram; // 1 ms bins
} g_delay;

/// Route from the source of a data flow to its destination
struct RouteRecord
{
    uint32_t node;
    Ipv4Address dst;
    Ipv4Address nextHop;
    double start;
    double end;
    bool leftTruncated; // existed before the flow started
    std::string reason;
};

struct OpenRoute
{
    Ipv4Address nextHop;
    double start;
};

typedef std::pair<uint32_t, Ipv4Address> RouteKey; // source node, destination
std::map<RouteKey, double> g_flowStart;            // earliest start of a flow of this pair
std::map<RouteKey, OpenRoute> g_openRoutes;        // currently valid routes
std::vector<RouteRecord> g_routes;                 // ended routes
double g_trafficStop = 0;

/// Close a route, limited to the time in which the flow is active.
void
CloseRoute(RouteKey key, double end, std::string reason)
{
    auto it = g_openRoutes.find(key);
    if (it == g_openRoutes.end())
    {
        return;
    }
    double flowStart = g_flowStart.at(key);
    double start = std::max(it->second.start, flowStart);
    if (end >= g_trafficStop)
    {
        end = g_trafficStop;
        reason = "end";
    }
    if (end > start)
    {
        g_routes.push_back({key.first,
                            key.second,
                            it->second.nextHop,
                            start,
                            end,
                            it->second.start < flowStart,
                            reason});
    }
    g_openRoutes.erase(it);
}

void
RouteEventTrace(uint32_t node,
                Ipv4Address dst,
                Ipv4Address nextHop,
                aodv::RouteEvent event,
                Time when)
{
    RouteKey key(node, dst);
    if (g_flowStart.find(key) == g_flowStart.end())
    {
        return;
    }
    double t = when.GetSeconds();
    switch (event)
    {
    case aodv::ROUTE_UP:
        g_openRoutes[key] = {nextHop, t};
        break;
    case aodv::ROUTE_NEXT_HOP_CHANGED:
        CloseRoute(key, t, "changed");
        g_openRoutes[key] = {nextHop, t};
        break;
    case aodv::ROUTE_BROKEN:
        CloseRoute(key, t, "broken");
        break;
    case aodv::ROUTE_EXPIRED:
        CloseRoute(key, t, "expired");
        break;
    case aodv::ROUTE_REMOVED:
        CloseRoute(key, t, "removed");
        break;
    }
}

void
RreqOriginatedTrace(Ipv4Address /*dst*/, uint32_t /*id*/, bool newDiscovery)
{
    g_search.attempts++;
    g_search.discoveries += newDiscovery;
}

void
RreqTimeoutTrace(Ipv4Address /*dst*/, bool gaveUp)
{
    g_search.timeouts++;
    g_search.failures += gaveUp;
}

void
RrepAtOriginTrace(Ipv4Address /*dst*/, uint32_t answeredId, uint32_t latestId)
{
    g_search.rreps++;
    g_search.lateRreps += (answeredId < latestId);
}

void
RreqDelayTrace(Time delay)
{
    double ms = delay.ToDouble(Time::MS);
    g_delay.n++;
    g_delay.sum += ms;
    g_delay.sumSq += ms * ms;
    g_delay.capped += (ms >= g_delay.maxDelayMs);
    g_delay.histogram[static_cast<uint32_t>(ms)]++;
}

/// Hop count of every delivered data packet
void
LocalDeliverTrace(const Ipv4Header& header, Ptr<const Packet> packet, uint32_t /*iface*/)
{
    if (header.GetProtocol() != UDP_PROTOCOL)
    {
        return;
    }
    UdpHeader udp;
    packet->PeekHeader(udp);
    if (udp.GetDestinationPort() != DATA_PORT)
    {
        return;
    }
    g_hops.packets++;
    g_hops.hops += DEFAULT_TTL - header.GetTtl() + 1;
}

/// Open a CSV file for appending; write the header if it is new, refuse a different header.
std::ofstream
OpenCsv(const std::string& name, const std::string& header)
{
    bool newFile = true;
    {
        std::ifstream in(name);
        std::string first;
        if (std::getline(in, first))
        {
            newFile = false;
            NS_ABORT_MSG_IF(first != header, name << " exists with different columns");
        }
    }
    std::ofstream out(name, std::ios::app);
    NS_ABORT_MSG_IF(!out, "Can not write " << name);
    if (newFile)
    {
        out << header << "\n";
    }
    return out;
}

void
Progress(double step)
{
    std::cerr << "t=" << Simulator::Now().GetSeconds() << " s" << std::endl;
    Simulator::Schedule(Seconds(step), &Progress, step);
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
    bool randomControl = false;
    bool destOnly = false;
    bool hello = true;

    // Run control
    uint32_t run = 1;
    uint32_t seed = 12345;
    std::string out = "results.csv";
    bool pcap = false;
    double progress = 0.0;
    bool traces = true;
    std::string routeLog;
    std::string delayLog;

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
    cmd.AddValue("delayUnitMs", "RREQ processing delay per unit penalty [ms]", delayUnitMs);
    cmd.AddValue("maxDelayMs", "Upper bound of velocity delay [ms]", maxDelayMs);
    cmd.AddValue("randomControl",
                 "Control experiment: delay from the speed of a random node (needs alpha > 0)",
                 randomControl);
    cmd.AddValue("destOnly", "Set AODV DestinationOnly (only destination answers RREQ)", destOnly);
    cmd.AddValue("hello", "Enable AODV HELLO messages", hello);
    cmd.AddValue("run", "Run number (RngRun)", run);
    cmd.AddValue("seed", "RNG seed", seed);
    cmd.AddValue("out", "CSV file to append results to", out);
    cmd.AddValue("traces", "Collect the measurements added in v2", traces);
    cmd.AddValue("routeLog", "CSV file for the lifetime of each source route", routeLog);
    cmd.AddValue("delayLog", "CSV file for the histogram of velocity delays", delayLog);
    cmd.AddValue("pcap", "Write pcap traces", pcap);
    cmd.AddValue("progress", "Print simulation time to stderr every N seconds (0 = off)", progress);
    cmd.Parse(argc, argv);

    NS_ABORT_MSG_IF(nNodes < 2, "Need at least 2 nodes");
    NS_ABORT_MSG_IF(minSpeed > maxSpeed, "minSpeed > maxSpeed");
    NS_ABORT_MSG_IF(randomControl && alpha <= 0, "--randomControl=1 needs --alpha > 0");
    NS_ABORT_MSG_IF(!traces && !(routeLog.empty() && delayLog.empty()),
                    "--routeLog and --delayLog need --traces=1");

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
    aodv.Set("VelocityRandomControl", BooleanValue(randomControl));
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
    g_trafficStop = trafficStop;
    std::ostringstream flowPairs; // source-destination of each flow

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
        double start = trafficStart + startJitter->GetValue(0.0, 1.0);
        app.Start(Seconds(start));
        app.Stop(Seconds(trafficStop));

        flowPairs << (f ? ";" : "") << s << "-" << d;
        auto [it, isNew] = g_flowStart.insert({RouteKey(s, ifaces.GetAddress(d)), start});
        it->second = std::min(it->second, start);
    }

    // ---------------- Tracing ----------------
    Config::ConnectWithoutContext("/NodeList/*/$ns3::Ipv4L3Protocol/Tx", MakeCallback(&Ipv4TxTrace));
    if (traces)
    {
        g_delay.maxDelayMs = maxDelayMs;
        Config::ConnectWithoutContext("/NodeList/*/$ns3::Ipv4L3Protocol/LocalDeliver",
                                      MakeCallback(&LocalDeliverTrace));
        for (uint32_t i = 0; i < nNodes; ++i)
        {
            Ptr<aodv::RoutingProtocol> p = nodes.Get(i)->GetObject<aodv::RoutingProtocol>();
            NS_ABORT_MSG_IF(!p, "Node without AODV");
            bool ok = p->TraceConnectWithoutContext("RouteEvent",
                                                    MakeBoundCallback(&RouteEventTrace, i));
            ok &= p->TraceConnectWithoutContext("RreqOriginated",
                                                MakeCallback(&RreqOriginatedTrace));
            ok &= p->TraceConnectWithoutContext("RreqTimeout", MakeCallback(&RreqTimeoutTrace));
            ok &= p->TraceConnectWithoutContext("RrepAtOrigin", MakeCallback(&RrepAtOriginTrace));
            ok &= p->TraceConnectWithoutContext("RreqDelay", MakeCallback(&RreqDelayTrace));
            NS_ABORT_MSG_IF(!ok, "AODV trace source missing");
        }
    }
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

    // Routes still valid at the end (CloseRoute limits them to the end of the traffic)
    while (!g_openRoutes.empty())
    {
        CloseRoute(g_openRoutes.begin()->first, simTime, "end");
    }
    std::map<std::string, uint64_t> routeEnds;
    for (const auto& route : g_routes)
    {
        routeEnds[route.reason]++;
    }
    double avgHops = g_hops.packets ? static_cast<double>(g_hops.hops) / g_hops.packets : 0.0;
    double delayMean = g_delay.n ? g_delay.sum / g_delay.n : 0.0;
    double delaySd =
        g_delay.n ? std::sqrt(std::max(0.0, g_delay.sumSq / g_delay.n - delayMean * delayMean))
                  : 0.0; // population standard deviation
    double cappedFrac = g_delay.n ? static_cast<double>(g_delay.capped) / g_delay.n : 0.0;

    if (traces)
    {
        std::cout << "  hops=" << avgHops << "  discoveries=" << g_search.discoveries
                  << " attempts=" << g_search.attempts << " timeouts=" << g_search.timeouts
                  << " late RREP=" << g_search.lateRreps << "/" << g_search.rreps << "\n"
                  << "  velocity delay: mean=" << delayMean << " ms sd=" << delaySd
                  << " ms at cap=" << 100 * cappedFrac << "%  source routes=" << g_routes.size()
                  << " broken=" << routeEnds["broken"] << std::endl;
    }

    // The first 27 columns are identical to v1.
    std::ofstream csv =
        OpenCsv(out,
                "nNodes,mobility,minSpeed,maxSpeed,range,alpha,vMax,delayUnitMs,maxDelayMs,"
                "destOnly,nFlows,packetRate,simTime,seed,run,txPackets,rxPackets,pdr,"
                "delayMs,throughputKbps,rreq,rrep,rerr,rrepAck,ctrlPackets,ctrlBytes,nrl,"
                "randomControl,avgHops,rreqAttempts,discoveries,lateRrep,delayCount,delayMeanMs,"
                "delaySdMs,delayCapped,hopPackets,rreqTimeouts,failedDiscoveries,rrepAtOrigin,"
                "routesBroken,routesChanged,routesExpired,routesRemoved,routesEnd,traces,"
                "flowPairs");
    csv << nNodes << "," << mobility << "," << minSpeed << "," << maxSpeed << "," << range << ","
        << alpha << "," << vMax << "," << delayUnitMs << "," << maxDelayMs << ","
        << (destOnly ? 1 : 0) << "," << nFlows << "," << packetRate << "," << simTime << ","
        << seed << "," << run << "," << txPackets << "," << rxPackets << "," << pdr << ","
        << delayMs << "," << thrKbps << "," << g_ctrl.rreq << "," << g_ctrl.rrep << ","
        << g_ctrl.rerr << "," << g_ctrl.rrepAck << "," << ctrl << "," << g_ctrl.bytes << ","
        << nrl << "," << randomControl << "," << avgHops << "," << g_search.attempts << ","
        << g_search.discoveries << "," << g_search.lateRreps << "," << g_delay.n << ","
        << delayMean << "," << delaySd << "," << cappedFrac << "," << g_hops.packets << ","
        << g_search.timeouts << "," << g_search.failures << "," << g_search.rreps << ","
        << routeEnds["broken"] << "," << routeEnds["changed"] << "," << routeEnds["expired"]
        << "," << routeEnds["removed"] << "," << routeEnds["end"] << "," << traces << ","
        << flowPairs.str() << "\n";

    std::ostringstream id; // identifies the run in the log files
    id << nNodes << "," << mobility << "," << minSpeed << "," << maxSpeed << "," << destOnly
       << "," << alpha << "," << randomControl << "," << run << ",";
    const std::string idHeader =
        "nNodes,mobility,minSpeed,maxSpeed,destOnly,alpha,randomControl,run,";
    if (!routeLog.empty())
    {
        std::ofstream log =
            OpenCsv(routeLog, idHeader + "src,dst,nextHop,start,end,leftTruncated,reason");
        log << std::fixed << std::setprecision(6);
        for (const auto& route : g_routes)
        {
            log << id.str() << route.node << "," << route.dst << "," << route.nextHop << ","
                << route.start << "," << route.end << "," << route.leftTruncated << ","
                << route.reason << "\n";
        }
    }
    if (!delayLog.empty())
    {
        std::ofstream log = OpenCsv(delayLog, idHeader + "binMs,count");
        for (const auto& [bin, count] : g_delay.histogram)
        {
            log << id.str() << bin << "," << count << "\n";
        }
    }

    Simulator::Destroy();
    return 0;
}
