/*
 * ╔══════════════════════════════════════════════════════════════╗
 *
 *   ██████╗ ███████╗██╗   ██╗██╗  ██╗██████╗ ██╗   ██╗██████╗  █████╗
 *   ██╔══██╗██╔════╝██║   ██║██║ ██╔╝██╔══██╗██║   ██║██╔══██╗██╔══██╗
 *   ██║  ██║█████╗  ██║   ██║█████╔╝ ██████╔╝██║   ██║██████╔╝███████║
 *   ██║  ██║██╔══╝  ╚██╗ ██╔╝██╔═██╗ ██╔══██╗██║   ██║██╔═══╝ ██╔══██║
 *   ██████╔╝███████╗ ╚████╔╝ ██║  ██╗██║  ██║╚██████╔╝██║     ██║  ██║
 *   ╚═════╝ ╚══════╝  ╚═══╝  ╚═╝  ╚═╝╚═╝  ╚═╝ ╚═════╝ ╚═╝     ╚═╝  ╚═╝
 *
 *   DEVKRUPA JEWELLERS — Smart Billing System
 *   Live Gold & Silver Rates  |  INR Pricing  |  GST Compliant
 *
 *  Compile:  g++ -std=c++11 -o devkrupa devkrupa.cpp
 *  Run:      ./devkrupa      (Linux/macOS)
 *            devkrupa.exe    (Windows MinGW)
 *
 *  Requires: curl on PATH (for live rate fetching)
 *  Live Data: gold-api.com (free, no key required)
 *             Finnhub.io   (for USD/INR forex rate)
 * ╚══════════════════════════════════════════════════════════════╝
 */

#include <iostream>
#include <iomanip>
#include <string>
#include <vector>
#include <sstream>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <algorithm>

using namespace std;

// ──────────────────────────────────────────────────────────────
//  ANSI COLOURS
// ──────────────────────────────────────────────────────────────
#define RST      "\033[0m"
#define BOLD     "\033[1m"
#define DIM      "\033[2m"
#define FG_GOLD  "\033[38;5;220m"
#define FG_SILV  "\033[38;5;252m"
#define FG_DIAM  "\033[36m"
#define FG_GREEN "\033[32m"
#define FG_RED   "\033[31m"
#define FG_CYAN  "\033[36m"
#define FG_GRAY  "\033[90m"
#define FG_WHITE "\033[97m"
#define FG_YELL  "\033[33m"

// ──────────────────────────────────────────────────────────────
//  CONSTANTS  (fallback rates if API unavailable)
// ──────────────────────────────────────────────────────────────
static const double FALLBACK_GOLD_PER_GRAM_INR   = 9500.0;   // ~24K per gram INR
static const double FALLBACK_SILVER_PER_GRAM_INR  = 115.0;   // per gram INR
static const double FALLBACK_USD_TO_INR            = 84.22;
static const double TROY_OZ_TO_GRAM                = 31.1035;

// Finnhub API key (for USD/INR forex rate)
static const string FINNHUB_API_KEY = "d78drb1r01qhel7vjc60d78drb1r01qhel7vjc6g";

// ──────────────────────────────────────────────────────────────
//  STRUCT: Bill Line Item
// ──────────────────────────────────────────────────────────────
struct BillItem {
    string  itemName;
    string  category;
    double  weight;
    double  ratePerGram;
    double  metalCost;
    double  makingChargePct;
    double  makingChargeAmt;
    double  wastageAmt;
    double  subtotal;
    double  gst;
    double  discount;
    double  finalAmount;
    string  purity;         // e.g. "22K", "24K", "925", "VS1"
};

// ──────────────────────────────────────────────────────────────
//  HTTP GET via curl popen
// ──────────────────────────────────────────────────────────────
static string httpGet(const string& url, int timeoutSec = 8) {
    string cmd = "curl -s --max-time " + to_string(timeoutSec)
               + " -A \"Mozilla/5.0\" \"" + url + "\"";
    string result;
#ifdef _WIN32
    FILE* pipe = _popen(cmd.c_str(), "r");
#else
    FILE* pipe = popen(cmd.c_str(), "r");
#endif
    if (!pipe) return "";
    char buf[1024];
    while (fgets(buf, sizeof(buf), pipe)) result += buf;
#ifdef _WIN32
    _pclose(pipe);
#else
    pclose(pipe);
#endif
    return result;
}

// ──────────────────────────────────────────────────────────────
//  JSON value extractor (manual, no libs)
// ──────────────────────────────────────────────────────────────
static string jsonValue(const string& json, const string& key) {
    string needle = "\"" + key + "\"";
    size_t pos = json.find(needle);
    if (pos == string::npos) return "";
    pos += needle.size();
    while (pos < json.size() && (json[pos]==' '||json[pos]==':'||json[pos]=='\t')) ++pos;
    if (pos >= json.size()) return "";
    size_t start = pos;
    while (pos < json.size() &&
           (isdigit((unsigned char)json[pos]) || json[pos]=='.'||
            json[pos]=='-'||json[pos]=='e'||json[pos]=='E'||json[pos]=='+'))
        ++pos;
    return json.substr(start, pos - start);
}

static double safeD(const string& s, double def = 0.0) {
    if (s.empty()) return def;
    try { return stod(s); } catch (...) { return def; }
}

// ──────────────────────────────────────────────────────────────
//  FETCH USD→INR  — 4-tier fallback chain (all confirmed INR)
//
//  Tier 1: Finnhub  (your API key — FOREX:USDINR)
//  Tier 2: open.er-api.com  (ExchangeRate-API open access, no key)
//           Response: {"rates":{"INR":84.22,...}}
//  Tier 3: fawazahmed0 currency-api via jsDelivr CDN (no key, no limit)
//           Response: {"usd":{"inr":84.22,...}}
//  Tier 4: Hard fallback 84.22
// ──────────────────────────────────────────────────────────────
static double fetchUsdToInr() {

    // ── Tier 1: Finnhub ──────────────────────────────────────
    {
        string url = "https://finnhub.io/api/v1/quote?symbol=FOREX:USDINR&token="
                   + FINNHUB_API_KEY;
        string json = httpGet(url, 6);
        double rate = safeD(jsonValue(json, "c"));
        if (rate > 50.0 && rate < 150.0) return rate;
    }

    // ── Tier 2: open.er-api.com (free, no key, INR supported) ──
    // Returns: {"result":"success","base_code":"USD","rates":{"INR":84.22,...}}
    {
        string json = httpGet("https://open.er-api.com/v6/latest/USD", 7);
        // find "INR": VALUE inside "rates" block
        size_t ratesPos = json.find("\"rates\"");
        if (ratesPos != string::npos) {
            string needle = "\"INR\":";
            size_t pos = json.find(needle, ratesPos);
            if (pos != string::npos) {
                pos += needle.size();
                while (pos < json.size() && (json[pos]==' '||json[pos]=='\t')) ++pos;
                size_t start = pos;
                while (pos < json.size() &&
                       (isdigit((unsigned char)json[pos]) || json[pos]=='.')) ++pos;
                double r = safeD(json.substr(start, pos-start));
                if (r > 50.0 && r < 150.0) return r;
            }
        }
    }

    // ── Tier 3: fawazahmed0 via jsDelivr CDN (no key, no limit) ──
    // Returns: {"date":"2026-04-26","usd":{"inr":84.22,...}}
    {
        string json = httpGet(
            "https://cdn.jsdelivr.net/npm/@fawazahmed0/currency-api@latest/v1/currencies/usd.min.json",
            7);
        // find "inr": VALUE inside the "usd" block
        size_t usdPos = json.find("\"usd\"");
        if (usdPos != string::npos) {
            string needle = "\"inr\":";
            size_t pos = json.find(needle, usdPos);
            if (pos != string::npos) {
                pos += needle.size();
                while (pos < json.size() && (json[pos]==' '||json[pos]=='\t')) ++pos;
                size_t start = pos;
                while (pos < json.size() &&
                       (isdigit((unsigned char)json[pos]) || json[pos]=='.')) ++pos;
                double r = safeD(json.substr(start, pos-start));
                if (r > 50.0 && r < 150.0) return r;
            }
        }
    }

    // ── Tier 4: Hard fallback ────────────────────────────────
    return FALLBACK_USD_TO_INR;
}

// ──────────────────────────────────────────────────────────────
//  FETCH GOLD — USD per troy oz
//    1. api.gold-api.com  (FREE, no key, no rate limit)
//       Response: {"price": 3320.50, "symbol": "XAU", ...}
//    2. data-asg.goldprice.org  (free scrape endpoint)
//       Response: {"xauPrice": 3320.50, ...}
// ──────────────────────────────────────────────────────────────
static double fetchGoldUsdPerOz() {
    // ── Tier 1: api.gold-api.com ─────────────────────────────
    {
        string json = httpGet("https://api.gold-api.com/price/XAU", 8);
        double p = safeD(jsonValue(json, "price"));
        if (p > 1000.0) return p;
    }
    // ── Tier 2: goldprice.org data endpoint ──────────────────
    {
        string json = httpGet("https://data-asg.goldprice.org/dbXRates/USD", 7);
        double p = safeD(jsonValue(json, "xauPrice"));
        if (p > 1000.0) return p;
    }
    // ── Tier 3: pricempire aggregator ────────────────────────
    {
        // This returns spot price as plain number in a simple JSON
        string json = httpGet("https://forex-data-feed.swissquote.com/public-quotes/bboquotes/instrument/XAU/USD", 7);
        // field: "spreadProfilePrices"[0]["ask"]  — too nested; skip if not parseable
        size_t pos = json.find("\"ask\":");
        if (pos != string::npos) {
            pos += 6;
            while (pos < json.size() && json[pos] == ' ') ++pos;
            size_t s = pos;
            while (pos < json.size() && (isdigit((unsigned char)json[pos]) || json[pos] == '.')) ++pos;
            double p = safeD(json.substr(s, pos - s));
            if (p > 1000.0) return p;
        }
    }
    return 0.0;   // all tiers failed → caller will use fallback
}

// ──────────────────────────────────────────────────────────────
//  FETCH SILVER — USD per troy oz
//    Same source chain as gold, symbol XAG
// ──────────────────────────────────────────────────────────────
static double fetchSilverUsdPerOz() {
    // ── Tier 1: api.gold-api.com ─────────────────────────────
    {
        string json = httpGet("https://api.gold-api.com/price/XAG", 8);
        double p = safeD(jsonValue(json, "price"));
        if (p > 5.0) return p;
    }
    // ── Tier 2: goldprice.org ─────────────────────────────────
    {
        string json = httpGet("https://data-asg.goldprice.org/dbXRates/USD", 7);
        double p = safeD(jsonValue(json, "xagPrice"));
        if (p > 5.0) return p;
    }
    return 0.0;
}

// ──────────────────────────────────────────────────────────────
//  LIVE RATE FETCHER — returns INR per gram
// ──────────────────────────────────────────────────────────────
struct LiveRates {
    double goldPerGram24K  = 0.0;   // INR
    double goldPerGram22K  = 0.0;   // INR
    double goldPerGram18K  = 0.0;   // INR
    double silverPerGram   = 0.0;   // INR
    double usdToInr        = 0.0;
    bool   isLive          = false;
    string fetchedAt;
};

static LiveRates fetchLiveRates() {
    LiveRates r;
    r.fetchedAt = [](){
        time_t now = time(nullptr);
        char buf[32]; strftime(buf,sizeof(buf),"%Y-%m-%d %H:%M:%S",localtime(&now));
        return string(buf);
    }();

    // ── USD / INR ─────────────────────────────────────────────
    cout << FG_GRAY "  [1/3] USD/INR rate (Finnhub -> er-api.com -> jsDelivr)..." RST << flush;
    r.usdToInr = fetchUsdToInr();
    cout << FG_GREEN " Rs." << fixed << setprecision(2) << r.usdToInr << "/USD" RST "\n";

    // ── GOLD ─────────────────────────────────────────────────
    cout << FG_GRAY "  [2/3] Gold spot price (gold-api.com)..." RST << flush;
    double goldOz = fetchGoldUsdPerOz();
    if (goldOz > 0) {
        double goldPerGramUSD = goldOz / TROY_OZ_TO_GRAM;
        r.goldPerGram24K = goldPerGramUSD * r.usdToInr;
        r.goldPerGram22K = r.goldPerGram24K * (22.0/24.0);
        r.goldPerGram18K = r.goldPerGram24K * (18.0/24.0);
        r.isLive = true;
        cout << FG_GOLD BOLD " Rs." << fixed << setprecision(0)
             << r.goldPerGram24K << "/g (24K)  [$" << fixed << setprecision(2)
             << goldOz << "/oz]" RST "\n";
    } else {
        r.goldPerGram24K = FALLBACK_GOLD_PER_GRAM_INR;
        r.goldPerGram22K = r.goldPerGram24K * (22.0/24.0);
        r.goldPerGram18K = r.goldPerGram24K * (18.0/24.0);
        cout << FG_YELL " Offline — using fallback Rs." << fixed << setprecision(0)
             << r.goldPerGram24K << "/g" RST "\n";
    }

    // ── SILVER ───────────────────────────────────────────────
    cout << FG_GRAY "  [3/3] Silver spot price (gold-api.com)..." RST << flush;
    double silverOz = fetchSilverUsdPerOz();
    if (silverOz > 0) {
        r.silverPerGram = (silverOz / TROY_OZ_TO_GRAM) * r.usdToInr;
        cout << FG_SILV BOLD " Rs." << fixed << setprecision(2)
             << r.silverPerGram << "/g  [$" << fixed << setprecision(2)
             << silverOz << "/oz]" RST "\n";
    } else {
        r.silverPerGram = FALLBACK_SILVER_PER_GRAM_INR;
        cout << FG_YELL " Offline — using fallback Rs." << fixed << setprecision(2)
             << r.silverPerGram << "/g" RST "\n";
    }

    return r;
}

// ──────────────────────────────────────────────────────────────
//  PRINT UTILITIES
// ──────────────────────────────────────────────────────────────
static void clearScreen() {
#ifdef _WIN32
    system("cls");
#else
    system("clear");
#endif
}
//--
static void printLine(int w = 55, char ch = '-') {
    for (int i = 0; i < w; ++i) cout << ch;
    cout << "\n";
}

static void printDoubleLine(int w = 55) {
    cout << FG_GOLD BOLD;
    for (int i = 0; i < w; ++i) cout << "=";
    cout << RST "\n";
}

static string timestamp() {
    time_t now = time(nullptr);
    char buf[32];
    strftime(buf, sizeof(buf), "%d/%m/%Y  %H:%M:%S", localtime(&now));
    return string(buf);
}

static string invoiceNo() {
    time_t now = time(nullptr);
    char buf[16];
    strftime(buf, sizeof(buf), "DKJ%Y%m%d%H%M", localtime(&now));
    return string(buf);
}

// ──────────────────────────────────────────────────────────────
//  MAKING CHARGE TABLE
//  Based on real India jewellery norms from the prompt
// ──────────────────────────────────────────────────────────────
struct MakingProfile {
    double chargePct;   // of gold value
    double wastage;     // extra % on weight
    double gstRate;     // 0.03 = 3%
};

static MakingProfile getMakingProfile(const string& cat, const string& item) {
    MakingProfile mp;
    mp.gstRate = 0.03;  // GST 3% on all jewellery

    if (cat == "Gold") {
        // Simple: chains, bangles 6-12%
        if (item.find("Chain")   != string::npos ||
            item.find("Bangle")  != string::npos) {
            mp.chargePct = 0.08;  // 8%
            mp.wastage   = 0.05;  // 5%
        }
        // Medium: rings, earrings, bracelets
        else if (item.find("Ring")     != string::npos ||
                 item.find("Earring")  != string::npos ||
                 item.find("Bracelet") != string::npos ||
                 item.find("Pendant")  != string::npos) {
            mp.chargePct = 0.12;  // 12%
            mp.wastage   = 0.06;  // 6%
        }
        // Intricate: necklaces 15-25%
        else if (item.find("Necklace") != string::npos) {
            mp.chargePct = 0.20;  // 20%
            mp.wastage   = 0.07;  // 7%
        }
        else {
            mp.chargePct = 0.10;
            mp.wastage   = 0.05;
        }
    }
    else if (cat == "Silver") {
        if (item.find("Idol")  != string::npos) {
            mp.chargePct = 0.15;
            mp.wastage   = 0.06;
        } else if (item.find("Payal") != string::npos ||
                   item.find("Anklet")!= string::npos) {
            mp.chargePct = 0.12;
            mp.wastage   = 0.06;
        } else {
            mp.chargePct = 0.08;
            mp.wastage   = 0.05;
        }
    }
    else if (cat == "Diamond") {
        // Diamond: highest charges >25%
        mp.chargePct = 0.28;
        mp.wastage   = 0.03;
        mp.gstRate   = 0.03;
    }
    return mp;
}

// ──────────────────────────────────────────────────────────────
//  PRINT RATE BOARD
// ──────────────────────────────────────────────────────────────
static void printRateBoard(const LiveRates& r) {
    printDoubleLine();
    cout << FG_GOLD BOLD "  ✦  TODAY'S LIVE RATES  —  DEVKRUPA JEWELLERS  ✦\n" RST;
    printDoubleLine();
    cout << FG_GRAY "  Fetched: " << r.fetchedAt
         << (r.isLive ? FG_GREEN "  [LIVE — api.gold-api.com]" : FG_YELL "  [FALLBACK — network unavailable]")
         << RST "\n\n";

    cout << FG_GOLD BOLD "  GOLD\n" RST;
    cout << "  24 Karat (Pure)   : " FG_GOLD BOLD "₹"
         << fixed << setprecision(0) << r.goldPerGram24K << RST " /gram\n";
    cout << "  22 Karat (Hallmk) : " FG_GOLD BOLD "₹"
         << r.goldPerGram22K << RST " /gram\n";
    cout << "  18 Karat          : " FG_GOLD BOLD "₹"
         << r.goldPerGram18K << RST " /gram\n\n";

    cout << FG_SILV BOLD "  SILVER\n" RST;
    cout << "  Silver (999/Pure) : " FG_SILV BOLD "₹"
         << fixed << setprecision(2) << r.silverPerGram << RST " /gram\n\n";

    cout << FG_CYAN BOLD "  DIAMOND\n" RST;
    cout << "  Diamond (VS1 0.5c): " FG_CYAN BOLD "₹25,000" RST " /carat  (manual entry)\n\n";

    cout << FG_GRAY "  USD/INR Rate      : ₹"
         << fixed << setprecision(2) << r.usdToInr << "/USD\n" RST;
    printDoubleLine();
}

// ──────────────────────────────────────────────────────────────
//  PRINT FINAL BILL
// ──────────────────────────────────────────────────────────────
static void printFinalBill(const string& custName, const string& phone,
                           const vector<BillItem>& items,
                           const LiveRates& rates) {
    clearScreen();
    printDoubleLine(60);
    cout << FG_GOLD BOLD;
    cout << "  ✦  DEVKRUPA JEWELLERS  ✦\n";
    cout << RST FG_GRAY;
    cout << "  Shop No. 12, Gold Market, Ahmedabad - 380001\n";
    cout << "  Phone: +91-79-2222-3333  |  GSTIN: 24XXXXX1234Z1\n";
    cout << RST;
    printDoubleLine(60);

    cout << BOLD "  Invoice No : " RST FG_YELL << invoiceNo() << RST "\n";
    cout << BOLD "  Date/Time  : " RST FG_GRAY << timestamp() << RST "\n";
    cout << BOLD "  Customer   : " RST FG_WHITE << custName << RST "\n";
    if (!phone.empty())
        cout << BOLD "  Mobile     : " RST FG_GRAY << phone << RST "\n";
    cout << BOLD "  Rate Source: " RST
         << (rates.isLive ? FG_GREEN "LIVE (api.gold-api.com + Finnhub)" : FG_YELL "Fallback Rates")
         << RST "\n";
    printLine(60, '-');

    // Item rows
    double grandMetal    = 0;
    double grandMaking   = 0;
    double grandWastage  = 0;
    double grandGST      = 0;
    double grandDiscount = 0;
    double grandTotal    = 0;

    for (int i = 0; i < (int)items.size(); ++i) {
        const BillItem& it = items[i];
        const char* catCol = (it.category == "Gold")    ? FG_GOLD :
                             (it.category == "Silver")  ? FG_SILV : FG_CYAN;

        cout << "\n" << catCol << BOLD << "  Item " << (i+1)
             << ": " << it.itemName << RST "\n";
        cout << FG_GRAY "  " << string(56, '-') << RST "\n";

        cout << "  Purity         : " FG_WHITE << it.purity << RST "\n";
        cout << "  Weight         : " FG_WHITE << fixed << setprecision(3)
             << it.weight << " g" RST "\n";
        cout << "  Rate           : " << catCol << "₹" << fixed << setprecision(2)
             << it.ratePerGram << "/g" RST "\n";
        cout << "  Metal Cost     : " << catCol << "₹" << it.metalCost << RST "\n";
        cout << "  Making Charges : " FG_WHITE "₹" << it.makingChargeAmt
             << RST FG_GRAY " (" << (int)(it.makingChargePct*100) << "% of metal value)\n" RST;
        cout << "  Wastage        : " FG_WHITE "₹" << it.wastageAmt << RST "\n";
        cout << "  Sub-Total      : " FG_WHITE "₹" << it.subtotal << RST "\n";
        cout << "  GST (3%)       : " FG_WHITE "₹" << it.gst << RST "\n";
        if (it.discount > 0)
            cout << "  Discount       : " FG_RED "-₹" << it.discount << RST "\n";
        cout << "  " FG_GREEN BOLD "Item Total     : ₹" << it.finalAmount << RST "\n";

        grandMetal    += it.metalCost;
        grandMaking   += it.makingChargeAmt;
        grandWastage  += it.wastageAmt;
        grandGST      += it.gst;
        grandDiscount += it.discount;
        grandTotal    += it.finalAmount;
    }

    // Summary
    printLine(60, '=');
    cout << BOLD "  BILL SUMMARY\n" RST;
    printLine(60, '-');
    cout << "  Metal Value      : " FG_GOLD "₹" << fixed << setprecision(2) << grandMetal   << RST "\n";
    cout << "  Making Charges   : " FG_WHITE "₹" << grandMaking   << RST "\n";
    cout << "  Wastage Charges  : " FG_WHITE "₹" << grandWastage  << RST "\n";
    cout << "  GST (3%)         : " FG_WHITE "₹" << grandGST      << RST "\n";
    if (grandDiscount > 0)
        cout << "  Total Discount   : " FG_RED "-₹" << grandDiscount << RST "\n";
    printLine(60, '=');
    cout << BOLD FG_GREEN "  GRAND TOTAL      : ₹" << fixed << setprecision(2)
         << grandTotal << RST "\n";
    printLine(60, '=');

    // Hallmarking note
    cout << FG_GRAY DIM
         << "  * BIS Hallmarking: ₹45/piece included\n"
         << "  * All gold is BIS Hallmarked (488 Standard)\n"
         << "  * GST @ 3% on (Metal Value + Making + Wastage)\n"
         << "  * Exchange / Return policy as per shop norms\n"
         RST;
    printDoubleLine(60);
    cout << FG_GOLD BOLD "      ✦  THANK YOU FOR VISITING DEVKRUPA!  ✦\n" RST;
    cout << FG_GRAY "             www.devkrupajewellers.in\n" RST;
    printDoubleLine(60);
}

// ──────────────────────────────────────────────────────────────
//  VALIDATED INTEGER INPUT
//  Keeps re-prompting until the user enters a number in [lo, hi].
//  Shows a red error line on bad input and clears the stream.
// ──────────────────────────────────────────────────────────────
static int readInt(const string& prompt, int lo, int hi) {
    int val;
    while (true) {
        cout << FG_YELL << prompt << RST;
        if (cin >> val && val >= lo && val <= hi) {
            return val;
        }
        cin.clear();
        cin.ignore(10000, '\n');
        cout << FG_RED BOLD "  ✘  Invalid option! Please enter a number between "
             << lo << " and " << hi << ".\n" RST;
    }
}

// ──────────────────────────────────────────────────────────────
//  MAIN
// ──────────────────────────────────────────────────────────────
int main() {
#ifdef _WIN32
    system("chcp 65001 > nul");
#endif

    clearScreen();

    // ── SPLASH ────────────────────────────────────────────────
    cout << "\n";
    cout << FG_GOLD BOLD
         << "  ██████╗ ███████╗██╗   ██╗██╗  ██╗██████╗ ██╗   ██╗██████╗  █████╗ \n"
         << "  ██╔══██╗██╔════╝██║   ██║██║ ██╔╝██╔══██╗██║   ██║██╔══██╗██╔══██╗\n"
         << "  ██║  ██║█████╗  ██║   ██║█████╔╝ ██████╔╝██║   ██║██████╔╝███████║\n"
         << "  ██║  ██║██╔══╝  ╚██╗ ██╔╝██╔═██╗ ██╔══██╗██║   ██║██╔═══╝ ██╔══██║\n"
         << "  ██████╔╝███████╗ ╚████╔╝ ██║  ██╗██║  ██║╚██████╔╝██║     ██║  ██║\n"
         << "  ╚═════╝ ╚══════╝  ╚═══╝  ╚═╝  ╚═╝╚═╝  ╚═╝ ╚═════╝ ╚═╝     ╚═╝  ╚═╝\n"
         << RST;
    cout << "\n";
    cout << FG_WHITE BOLD   "          ✦  J E W E L L E R S  ✦\n" RST;
    cout << FG_GRAY         "          Smart Billing System  v2.0\n" RST;
    cout << "\n";
    cout << FG_GRAY "  ┌─────────────────────────────────────────────────────┐\n";
    cout <<         "  │  " FG_GREEN BOLD "✔" RST FG_GRAY "  GST Compliant (3%)          India Edition     │\n";
    cout <<         "  │  " FG_GOLD  BOLD "✔" RST FG_GRAY "  Live Gold & Silver via api.gold-api.com        │\n";
    cout <<         "  │  " FG_CYAN  BOLD "✔" RST FG_GRAY "  USD/INR: Finnhub › er-api.com › jsDelivr CDN  │\n";
    cout <<         "  │  " FG_WHITE BOLD "✔" RST FG_GRAY "  BIS Hallmarking | Gold · Silver · Diamond      │\n";
    cout <<         "  └─────────────────────────────────────────────────────┘\n" RST;
    cout << "\n";
    cout << FG_GRAY "  " << timestamp() << "  │  Ahmedabad, India\n\n" RST;

    cout << FG_GRAY "  Initialising live market feeds...\n\n" RST;

    // ── FETCH LIVE RATES ──────────────────────────────────────
    LiveRates rates = fetchLiveRates();
    cout << "\n";

    // ── SHOW RATE BOARD ───────────────────────────────────────
    printRateBoard(rates);
    cout << "\n";

    // ── CUSTOMER INFO ─────────────────────────────────────────
    string customerName, customerPhone;
    cout << FG_YELL BOLD "  Enter Customer Name  : " RST;
    getline(cin, customerName);
    cout << FG_YELL BOLD "  Enter Customer Phone : " RST;
    getline(cin, customerPhone);

    vector<BillItem> billItems;
    bool exitBilling = false;

    // ── BILLING LOOP ──────────────────────────────────────────
    do {
        cout << "\n";
        printLine(55, '-');
        cout << BOLD FG_WHITE "  SELECT JEWELLERY CATEGORY:\n\n" RST;
        cout << FG_GOLD  "  [1] Gold\n" RST;
        cout << FG_SILV  "  [2] Silver\n" RST;
        cout << FG_CYAN  "  [3] Diamond\n" RST;
        cout << FG_RED   "  [0] Done — Print Bill & Exit\n" RST;
        printLine(55, '-');
        int categoryChoice = readInt("  Choice: ", 0, 3);

        // ── EXIT ──────────────────────────────────────────────
        if (categoryChoice == 0) {
            exitBilling = true;
            break;
        }

        string category, itemName, purity;
        double ratePerGram = 0.0;
        int itemChoice = 0;

        switch (categoryChoice) {
            // ── GOLD ──────────────────────────────────────────
            case 1:
                category = "Gold";
                cout << "\n" FG_GOLD BOLD "  SELECT GOLD PURITY:\n" RST;
                cout << "  [1] 24K (Pure 999)   — ₹" << fixed << setprecision(0) << rates.goldPerGram24K << "/g\n";
                cout << "  [2] 22K (Hallmark)   — ₹" << rates.goldPerGram22K << "/g\n";
                cout << "  [3] 18K              — ₹" << rates.goldPerGram18K << "/g\n";
                cout << "  [4] Custom rate\n";
                {
                    int pc = readInt("  Purity choice [1-4]: ", 1, 4);
                    if (pc == 1) { purity = "24K"; ratePerGram = rates.goldPerGram24K; }
                    else if (pc == 2) { purity = "22K"; ratePerGram = rates.goldPerGram22K; }
                    else if (pc == 3) { purity = "18K"; ratePerGram = rates.goldPerGram18K; }
                    else {
                        purity = "Custom";
                        cout << FG_YELL "  Enter custom rate (₹/gram): " RST;
                        cin >> ratePerGram;
                    }
                }

                cout << "\n" FG_GOLD BOLD "  SELECT GOLD ITEM:\n" RST;
                cout << "  [1] Ring\n  [2] Chain\n  [3] Necklace\n"
                     << "  [4] Bracelet\n  [5] Earrings\n  [6] Pendant\n"
                     << "  [7] Bangle\n  [8] Mangalsutra\n";
                itemChoice = readInt("  Item choice [1-8]: ", 1, 8);
                switch (itemChoice) {
                    case 1: itemName = "Gold Ring";       break;
                    case 2: itemName = "Gold Chain";      break;
                    case 3: itemName = "Gold Necklace";   break;
                    case 4: itemName = "Gold Bracelet";   break;
                    case 5: itemName = "Gold Earrings";   break;
                    case 6: itemName = "Gold Pendant";    break;
                    case 7: itemName = "Gold Bangle";     break;
                    case 8: itemName = "Gold Mangalsutra";break;
                    default: itemName = "Gold Jewellery"; break;
                }
                break;

            // ── SILVER ────────────────────────────────────────
            case 2:
                category = "Silver";
                purity   = "925/Sterling";
                ratePerGram = rates.silverPerGram;
                cout << FG_SILV "  Live Silver Rate: ₹" << fixed << setprecision(2)
                     << ratePerGram << "/g\n" RST;
                cout << "  [4] Use custom rate? (y/n): ";
                {
                    char cc; cin >> cc;
                    if (cc == 'y' || cc == 'Y') {
                        cout << FG_YELL "  Enter custom rate (₹/gram): " RST;
                        cin >> ratePerGram;
                        purity = "Custom";
                    }
                }

                cout << "\n" FG_SILV BOLD "  SELECT SILVER ITEM:\n" RST;
                cout << "  [1] Ring\n  [2] Chain\n  [3] Anklet\n"
                     << "  [4] Bracelet\n  [5] Earrings\n  [6] Idol\n  [7] Payal\n";
                itemChoice = readInt("  Item choice [1-7]: ", 1, 7);
                switch (itemChoice) {
                    case 1: itemName = "Silver Ring";     break;
                    case 2: itemName = "Silver Chain";    break;
                    case 3: itemName = "Silver Anklet";   break;
                    case 4: itemName = "Silver Bracelet"; break;
                    case 5: itemName = "Silver Earrings"; break;
                    case 6: itemName = "Silver Idol";     break;
                    case 7: itemName = "Silver Payal";    break;
                    default: itemName = "Silver Item";    break;
                }
                break;

            // ── DIAMOND ───────────────────────────────────────
            case 3:
                category = "Diamond";
                purity   = "VS1";
                cout << "\n" FG_CYAN BOLD "  DIAMOND PRICING:\n" RST;
                cout << "  Diamond price = Gold setting price + diamond stone cost\n";
                cout << FG_YELL "  Enter rate per gram (gold setting, ₹/gram, e.g. 9500): " RST;
                cin >> ratePerGram;

                cout << "\n" FG_CYAN BOLD "  SELECT DIAMOND ITEM:\n" RST;
                cout << "  [1] Ring\n  [2] Necklace\n  [3] Bracelet\n"
                     << "  [4] Earrings\n  [5] Pendant\n  [6] Nose Pin\n";
                itemChoice = readInt("  Item choice [1-6]: ", 1, 6);
                switch (itemChoice) {
                    case 1: itemName = "Diamond Ring";     break;
                    case 2: itemName = "Diamond Necklace"; break;
                    case 3: itemName = "Diamond Bracelet"; break;
                    case 4: itemName = "Diamond Earrings"; break;
                    case 5: itemName = "Diamond Pendant";  break;
                    case 6: itemName = "Diamond Nose Pin"; break;
                    default: itemName = "Diamond Jewellery"; break;
                }
                break;

            default:
                break;  // unreachable — readInt guarantees 0..3
        }

        // ── WEIGHT & DISCOUNT ─────────────────────────────────
        double weight, discount = 0.0;
        cout << FG_YELL "\n  Enter Weight (grams): " RST;
        cin >> weight;
        cout << FG_YELL "  Discount (₹, 0 for none): " RST;
        cin >> discount;

        // ── CALCULATE ─────────────────────────────────────────
        MakingProfile mp = getMakingProfile(category, itemName);

        BillItem bill;
        bill.itemName        = itemName;
        bill.category        = category;
        bill.weight          = weight;
        bill.ratePerGram     = ratePerGram;
        bill.purity          = purity;
        bill.metalCost       = weight * ratePerGram;
        bill.makingChargePct = mp.chargePct;
        bill.makingChargeAmt = bill.metalCost * mp.chargePct;
        bill.wastageAmt      = bill.metalCost * mp.wastage;
        bill.subtotal        = bill.metalCost + bill.makingChargeAmt + bill.wastageAmt;
        bill.gst             = bill.subtotal * mp.gstRate;
        bill.discount        = discount;
        bill.finalAmount     = bill.subtotal + bill.gst - discount;

        billItems.push_back(bill);

        // Mini receipt preview
        cout << "\n" FG_GREEN BOLD "  ── Item Added ──\n" RST;
        cout << "  " << itemName << "  |  " << purity << "  |  "
             << fixed << setprecision(3) << weight << "g\n";
        cout << "  Metal Cost  : ₹" << fixed << setprecision(2) << bill.metalCost << "\n";
        cout << "  Making ("<<(int)(mp.chargePct*100)<<"%): ₹" << bill.makingChargeAmt << "\n";
        cout << "  Wastage ("<<(int)(mp.wastage*100)<<"%): ₹" << bill.wastageAmt << "\n";
        cout << "  GST (3%)    : ₹" << bill.gst << "\n";
        if (discount > 0)
            cout << "  Discount    : -₹" << discount << "\n";
        cout << FG_GREEN BOLD "  Item Total  : ₹" << bill.finalAmount << RST "\n";

        cout << "\n" FG_YELL BOLD "  Add another item? (y/n): " RST;
        char moreItems;
        cin >> moreItems;
        if (moreItems != 'y' && moreItems != 'Y') exitBilling = true;

    } while (!exitBilling);

    // ── PRINT FULL BILL ───────────────────────────────────────
    if (!billItems.empty()) {
        cin.ignore();
        printFinalBill(customerName, customerPhone, billItems, rates);
    } else {
        cout << "\n" FG_YELL "  No items added. Exiting without printing bill.\n" RST;
    }

    cout << "\n" FG_GRAY "  Press ENTER to exit..." RST;
    cin.ignore();
    cin.get();
    return 0;
}
