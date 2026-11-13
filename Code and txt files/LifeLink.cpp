#include <iostream>
#include <vector>
#include <string>
#include <fstream>
#include <iomanip>
#include <limits>
#include <queue>
#include <algorithm>
#include <cmath>
#include <cctype>
#include <functional>
#include <sstream>
#include <cstdlib>
#include <ctime>

using namespace std;


// --------------------------- DATA MODELS ---------------------------

struct Donor {
    int id;
    string name;
    string gender; // "Male" or "Female"
    string bloodGroup;
    string phone;
    int location;
    bool available;
    bool bloodBankVerified; // demo flag; not a substitute for real screening
    long long lastDonationTime = 0; // Unix timestamp of last donation (0 = none)
};

struct BloodRequest {
    int id;
    string patientName;
    string bloodGroup;
    string hospital;
    int location;
    int units;
    int urgency; // 1 = Normal, 2 = High, 3 = Critical
    string status;
    int received = 0; // units already covered by selected donors
};

struct MatchResult {
    Donor donor;
    double distanceKm;
    double score;
};

// --------------------------- CONSTANTS ---------------------------

const string DONOR_FILE = "lifelink_donors.txt";
const string REQUEST_FILE = "lifelink_requests.txt";

const long long SECONDS_PER_DAY = 86400LL;
const int MALE_COOLDOWN_DAYS = 90;
const int FEMALE_COOLDOWN_DAYS = 120;

const vector<string> BLOOD_GROUPS = {
    "A+", "A-", "B+", "B-", "AB+", "AB-", "O+", "O-"
};

const vector<string> LOCATIONS = {
    "Mirpur", "Kazipara", "Agargaon", "Farmgate", "Dhanmondi", "Uttara"
};

// --------------------------- COOLDOWN AUTOMATION ---------------------------

int getCooldownDays(const string& gender) {
    return (gender == "Female") ? FEMALE_COOLDOWN_DAYS : MALE_COOLDOWN_DAYS;
}

int getRemainingCooldownDays(const Donor& d) {
    if (d.available || d.lastDonationTime <= 0) return 0;
    long long now = static_cast<long long>(time(nullptr));
    long long requiredSeconds = static_cast<long long>(getCooldownDays(d.gender)) * SECONDS_PER_DAY;
    long long elapsed = now - d.lastDonationTime;
    if (elapsed >= requiredSeconds) return 0;
    long long remainingSeconds = requiredSeconds - elapsed;
    return static_cast<int>((remainingSeconds + SECONDS_PER_DAY - 1) / SECONDS_PER_DAY);
}

// Automatically restores availability once 90 days (Male) or 120 days (Female) pass.
bool syncDonorAvailability(vector<Donor>& donors) {
    bool changed = false;
    long long now = static_cast<long long>(time(nullptr));

    for (Donor& d : donors) {
        if (!d.available && d.lastDonationTime > 0) {
            long long requiredSeconds = static_cast<long long>(getCooldownDays(d.gender)) * SECONDS_PER_DAY;
            if (now - d.lastDonationTime >= requiredSeconds) {
                d.available = true;
                d.lastDonationTime = 0;
                changed = true;
            }
        }
    }
    return changed;
}

// --------------------------- INPUT HELPERS ---------------------------

string trimText(const string& s) {
    size_t a = s.find_first_not_of(" \t\r\n");
    if (a == string::npos) return "";
    size_t b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

string readText(const string& prompt) {
    string value;
    cout << prompt;
    if (!getline(cin, value)) {
        cout << "\nInput closed. Exiting.\n";
        exit(0);
    }
    return trimText(value);
}

// Keeps asking until the person types something (used for names, phone, hospital).
string readRequiredText(const string& prompt) {
    while (true) {
        string v = readText(prompt);
        if (!v.empty()) return v;
        cout << "This field cannot be empty.\n";
    }
}

bool isValidPhone(const string& p) {
    int digits = 0;
    for (char c : p) {
        if (isdigit(static_cast<unsigned char>(c))) ++digits;
        else if (c != '+' && c != '-' && c != ' ') return false;
    }
    return digits >= 6 && digits <= 15;
}

string readPhone(const string& prompt) {
    while (true) {
        string v = readText(prompt);
        if (isValidPhone(v)) return v;
        cout << "Enter a valid phone number (6-15 digits; +, - and spaces allowed).\n";
    }
}

int readInt(const string& prompt, int minimum, int maximum) {
    while (true) {
        cout << prompt;
        string line;
        if (!getline(cin, line)) {
            cout << "\nInput closed. Exiting.\n";
            exit(0);
        }

        try {
            size_t used = 0;
            int value = stoi(line, &used);
            if (used == line.size() && value >= minimum && value <= maximum) {
                return value;
            }
        } catch (...) {
            // Ask again below.
        }
        cout << "Invalid input. Enter a number from "
             << minimum << " to " << maximum << ".\n";
    }
}

bool readYesNo(const string& prompt) {
    while (true) {
        string answer = readText(prompt + " (y/n): ");
        transform(answer.begin(), answer.end(), answer.begin(),
                  [](unsigned char c) { return static_cast<char>(tolower(c)); });
        if (answer == "y" || answer == "yes") return true;
        if (answer == "n" || answer == "no") return false;
        cout << "Please enter y or n.\n";
    }
}

string chooseGender() {
    cout << "\nGender:\n";
    cout << "  1. Male (90-day recovery period)\n";
    cout << "  2. Female (120-day recovery period)\n";
    int choice = readInt("Choose gender: ", 1, 2);
    return (choice == 1) ? "Male" : "Female";
}

int chooseBloodGroup() {
    cout << "\nBlood groups:\n";
    for (size_t i = 0; i < BLOOD_GROUPS.size(); ++i) {
        cout << "  " << (i + 1) << ". " << BLOOD_GROUPS[i] << "\n";
    }
    return readInt("Choose blood group: ", 1, 8) - 1;
}

int chooseLocation() {
    cout << "\nAreas:\n";
    for (size_t i = 0; i < LOCATIONS.size(); ++i) {
        cout << "  " << (i + 1) << ". " << LOCATIONS[i] << "\n";
    }
    return readInt("Choose area: ", 1, static_cast<int>(LOCATIONS.size())) - 1;
}

string urgencyName(int urgency) {
    if (urgency == 3) return "CRITICAL";
    if (urgency == 2) return "HIGH";
    return "NORMAL";
}

// --------------------------- DATABASE FILES ---------------------------
// Plain text files are used to keep this copy-paste project dependency-free.
// Each text field is stored with std::quoted so spaces are preserved.

void saveDonors(const vector<Donor>& donors) {
    ofstream file(DONOR_FILE);
    for (const Donor& d : donors) {
        file << d.id << ' '
             << quoted(d.name) << ' '
             << quoted(d.gender) << ' '
             << quoted(d.bloodGroup) << ' '
             << quoted(d.phone) << ' '
             << d.location << ' '
             << d.available << ' '
             << d.bloodBankVerified << ' '
             << d.lastDonationTime << '\n';
    }
}

void saveRequests(const vector<BloodRequest>& requests) {
    ofstream file(REQUEST_FILE);
    for (const BloodRequest& r : requests) {
        file << r.id << ' '
             << quoted(r.patientName) << ' '
             << quoted(r.bloodGroup) << ' '
             << quoted(r.hospital) << ' '
             << r.location << ' '
             << r.units << ' '
             << r.urgency << ' '
             << quoted(r.status) << ' '
             << r.received << '\n';
    }
}

void loadDonors(vector<Donor>& donors) {
    ifstream file(DONOR_FILE);
    string line;
    while (getline(file, line)) {
        istringstream in(line);
        Donor d;
        if (!(in >> d.id >> quoted(d.name) >> quoted(d.gender)
                 >> quoted(d.bloodGroup) >> quoted(d.phone)
                 >> d.location >> d.available >> d.bloodBankVerified)) {
            continue;
        }
        if (!(in >> d.lastDonationTime)) {
            d.lastDonationTime = 0;
        }
        if (d.location >= 0 && d.location < static_cast<int>(LOCATIONS.size())) {
            donors.push_back(d);
        }
    }
    if (syncDonorAvailability(donors)) {
        saveDonors(donors);
    }
}

void loadRequests(vector<BloodRequest>& requests) {
    ifstream file(REQUEST_FILE);
    string line;
    while (getline(file, line)) {
        istringstream in(line);
        BloodRequest r;
        if (!(in >> r.id >> quoted(r.patientName) >> quoted(r.bloodGroup)
                 >> quoted(r.hospital) >> r.location >> r.units
                 >> r.urgency >> quoted(r.status))) continue;
        if (!(in >> r.received)) r.received = 0; // older save files have no such field
        if (r.location >= 0 && r.location < static_cast<int>(LOCATIONS.size())) {
            requests.push_back(r);
        }
    }
}

int nextDonorId(const vector<Donor>& donors) {
    int largest = 0;
    for (const Donor& d : donors) largest = max(largest, d.id);
    return largest + 1;
}

int nextRequestId(const vector<BloodRequest>& requests) {
    int largest = 0;
    for (const BloodRequest& r : requests) largest = max(largest, r.id);
    return largest + 1;
}

// --------------------------- HASH-FREE SEARCH ---------------------------
// Linear Search is intentionally used. No Hash Table or hashing is used.

int findDonorIndexById(const vector<Donor>& donors, int id) {
    for (size_t i = 0; i < donors.size(); ++i) {
        if (donors[i].id == id) return static_cast<int>(i);
    }
    return -1;
}

int findRequestIndexById(const vector<BloodRequest>& requests, int id) {
    for (size_t i = 0; i < requests.size(); ++i) {
        if (requests[i].id == id) return static_cast<int>(i);
    }
    return -1;
}

// --------------------------- BLOOD COMPATIBILITY ---------------------------
// Simplified educational RBC compatibility table.
// Donor group -> recipient group compatibility is checked here.

bool isCompatible(const string& donorGroup, const string& patientGroup) {
    if (patientGroup == "A+")  return donorGroup == "A+" || donorGroup == "A-" || donorGroup == "O+" || donorGroup == "O-";
    if (patientGroup == "A-")  return donorGroup == "A-" || donorGroup == "O-";
    if (patientGroup == "B+")  return donorGroup == "B+" || donorGroup == "B-" || donorGroup == "O+" || donorGroup == "O-";
    if (patientGroup == "B-")  return donorGroup == "B-" || donorGroup == "O-";
    if (patientGroup == "AB+") return true;
    if (patientGroup == "AB-") return donorGroup == "AB-" || donorGroup == "A-" || donorGroup == "B-" || donorGroup == "O-";
    if (patientGroup == "O+")  return donorGroup == "O+" || donorGroup == "O-";
    if (patientGroup == "O-")  return donorGroup == "O-";
    return false;
}

// --------------------------- GRAPH + DIJKSTRA ---------------------------
// A small fixed demo road network. Edge weights are illustrative distances,
// not live road distances or navigation directions.

class RoadGraph {
private:
    vector<vector<pair<int, double>>> adj;

public:
    RoadGraph() {
        adj.resize(LOCATIONS.size());
        addRoad(0, 1, 1.5); // Mirpur - Kazipara
        addRoad(1, 2, 3.0); // Kazipara - Agargaon
        addRoad(2, 3, 3.5); // Agargaon - Farmgate
        addRoad(3, 4, 4.0); // Farmgate - Dhanmondi
        addRoad(0, 5, 7.0); // Mirpur - Uttara (demo connection)
        addRoad(1, 5, 6.0); // Kazipara - Uttara
        addRoad(2, 4, 5.0); // Agargaon - Dhanmondi
    }

    void addRoad(int u, int v, double weight) {
        adj[u].push_back({v, weight});
        adj[v].push_back({u, weight});
    }

    // Dijkstra with a min-priority queue. Fills `path` with node indices
    // from source to destination. Returns -1 if unreachable.
    double shortestPath(int source, int destination, vector<int>& path) const {
        const double INF = 1e18;
        vector<double> dist(adj.size(), INF);
        vector<int> parent(adj.size(), -1);

        priority_queue<pair<double, int>,
                       vector<pair<double, int>>,
                       greater<pair<double, int>>> pq;

        dist[source] = 0.0;
        pq.push({0.0, source});

        while (!pq.empty()) {
            auto current = pq.top();
            pq.pop();

            double currentDistance = current.first;
            int u = current.second;

            if (currentDistance > dist[u]) continue;
            if (u == destination) break;

            for (const auto& edge : adj[u]) {
                int v = edge.first;
                double weight = edge.second;

                if (dist[u] + weight < dist[v]) {
                    dist[v] = dist[u] + weight;
                    parent[v] = u;
                    pq.push({dist[v], v});
                }
            }
        }

        path.clear();
        if (dist[destination] == INF) return -1.0;
        for (int at = destination; at != -1; at = parent[at]) path.push_back(at);
        reverse(path.begin(), path.end());
        return dist[destination];
    }

    double shortestDistance(int source, int destination) const {
        vector<int> path;
        return shortestPath(source, destination, path);
    }

    void showLocations() const {
        cout << "\nNearby areas and distances:\n";
        for (size_t i = 0; i < LOCATIONS.size(); ++i) {
            cout << "  " << (i + 1) << ". " << left << setw(10) << LOCATIONS[i] << " -> ";
            for (size_t k = 0; k < adj[i].size(); ++k) {
                if (k) cout << ", ";
                cout << LOCATIONS[adj[i][k].first] << " (" << fixed << setprecision(1)
                     << adj[i][k].second << " km)";
            }
            cout << "\n";
        }
        cout << defaultfloat;
        cout << "Distances are approximate.\n";
    }

    void routeQuery() const {
        cout << "\n-- Route finder --\nFrom:";
        int from = chooseLocation();
        cout << "To:";
        int to = chooseLocation();

        vector<int> path;
        double d = shortestPath(from, to, path);
        if (d < 0) {
            cout << "No route found.\n";
            return;
        }
        cout << "\nSuggested route: ";
        for (size_t i = 0; i < path.size(); ++i) {
            if (i) cout << " -> ";
            cout << LOCATIONS[path[i]];
        }
        cout << "\nApprox. distance: " << fixed << setprecision(1) << d << " km\n"
             << defaultfloat;
    }
};

// --------------------------- MERGE SORT ---------------------------
// Sort donor matches by score (high to low); shorter distance breaks ties.

bool comesBefore(const MatchResult& a, const MatchResult& b) {
    if (a.score != b.score) return a.score > b.score;
    return a.distanceKm < b.distanceKm;
}

void mergeMatches(vector<MatchResult>& items, int left, int mid, int right) {
    vector<MatchResult> temp;
    int i = left;
    int j = mid + 1;

    while (i <= mid && j <= right) {
        if (comesBefore(items[i], items[j])) {
            temp.push_back(items[i++]);
        } else {
            temp.push_back(items[j++]);
        }
    }

    while (i <= mid) temp.push_back(items[i++]);
    while (j <= right) temp.push_back(items[j++]);

    for (int k = 0; k < static_cast<int>(temp.size()); ++k) {
        items[left + k] = temp[k];
    }
}

void mergeSort(vector<MatchResult>& items, int left, int right) {
    if (left >= right) return;
    int mid = left + (right - left) / 2;
    mergeSort(items, left, mid);
    mergeSort(items, mid + 1, right);
    mergeMatches(items, left, mid, right);
}

// --------------------------- CUSTOM MAX HEAP / PRIORITY QUEUE ---------------------------

class EmergencyPriorityQueue {
private:
    vector<BloodRequest> heap;

    static bool higherPriority(const BloodRequest& a, const BloodRequest& b) {
        if (a.urgency != b.urgency) return a.urgency > b.urgency;
        return a.id < b.id; // earlier request first if urgency is equal
    }

public:
    void push(const BloodRequest& request) {
        heap.push_back(request);
        int child = static_cast<int>(heap.size()) - 1;

        while (child > 0) {
            int parent = (child - 1) / 2;
            if (!higherPriority(heap[child], heap[parent])) break;
            swap(heap[child], heap[parent]);
            child = parent;
        }
    }

    bool empty() const {
        return heap.empty();
    }

    size_t size() const {
        return heap.size();
    }

    BloodRequest pop() {
        BloodRequest result = heap.front();
        heap.front() = heap.back();
        heap.pop_back();

        int parent = 0;
        while (true) {
            int left = parent * 2 + 1;
            int right = parent * 2 + 2;
            int best = parent;

            if (left < static_cast<int>(heap.size()) &&
                higherPriority(heap[left], heap[best])) best = left;

            if (right < static_cast<int>(heap.size()) &&
                higherPriority(heap[right], heap[best])) best = right;

            if (best == parent) break;
            swap(heap[parent], heap[best]);
            parent = best;
        }
        return result;
    }
};

void showEmergencyQueue(const vector<BloodRequest>& requests) {
    EmergencyPriorityQueue pq;

    for (const BloodRequest& r : requests) {
        if (r.status == "PENDING") pq.push(r);
    }

    if (pq.empty()) {
        cout << "\nNo pending emergency requests.\n";
        return;
    }

    cout << "\n====== PENDING EMERGENCY REQUESTS (MOST URGENT FIRST) ======\n";
    cout << left << setw(8) << "ID"
         << setw(20) << "Patient"
         << setw(10) << "Blood"
         << setw(12) << "Priority" << "\n";
    cout << string(50, '-') << "\n";

    while (!pq.empty()) {
        BloodRequest r = pq.pop();
        cout << left << setw(8) << r.id
             << setw(20) << r.patientName.substr(0, 18)
             << setw(10) << r.bloodGroup
             << setw(12) << urgencyName(r.urgency) << "\n";
    }
}

// --------------------------- CORE FEATURES ---------------------------

void registerDonor(vector<Donor>& donors) {
    Donor d;
    d.id = nextDonorId(donors);
    d.name = readRequiredText("Donor full name: ");
    d.gender = chooseGender();
    d.bloodGroup = BLOOD_GROUPS[chooseBloodGroup()];
    d.phone = readPhone("Phone number: ");
    d.location = chooseLocation();
    d.available = readYesNo("Is the donor currently available to donate?");
    d.bloodBankVerified = readYesNo("Has the donor's eligibility been verified by a blood bank/medical professional?");
    d.lastDonationTime = 0;

    donors.push_back(d);
    saveDonors(donors);
    cout << "\nDonor registered successfully. Donor ID: " << d.id << "\n";
}

void listDonors(vector<Donor>& donors) {
    if (syncDonorAvailability(donors)) saveDonors(donors);

    if (donors.empty()) {
        cout << "\nNo donors registered yet.\n";
        return;
    }

    cout << "\n================ DONOR LIST ================\n";
    cout << left << setw(7) << "ID"
         << setw(18) << "Name"
         << setw(8) << "Gender"
         << setw(7) << "Blood"
         << setw(15) << "Phone"
         << setw(12) << "Location"
         << setw(18) << "Available"
         << "Verified\n";
    cout << string(98, '-') << "\n";

    for (const Donor& d : donors) {
        string availText = "Yes";
        if (!d.available) {
            int rem = getRemainingCooldownDays(d);
            availText = (rem > 0) ? ("No (" + to_string(rem) + "d left)") : "No";
        }

        cout << left << setw(7) << d.id
             << setw(18) << d.name.substr(0, 16)
             << setw(8) << d.gender
             << setw(7) << d.bloodGroup
             << setw(15) << d.phone.substr(0, 13)
             << setw(12) << LOCATIONS[d.location]
             << setw(18) << availText
             << (d.bloodBankVerified ? "Yes" : "No") << "\n";
    }
}

void searchDonor(vector<Donor>& donors) {
    if (syncDonorAvailability(donors)) saveDonors(donors);

    int id = readInt("Enter donor ID: ", 1, 1000000000);
    int index = findDonorIndexById(donors, id);

    if (index == -1) {
        cout << "Donor not found.\n";
        return;
    }

    const Donor& d = donors[index];
    cout << "\nDonor found:\n";
    cout << "ID: " << d.id << "\nName: " << d.name
         << "\nGender: " << d.gender
         << "\nBlood group: " << d.bloodGroup
         << "\nPhone: " << d.phone
         << "\nLocation: " << LOCATIONS[d.location]
         << "\nAvailable: " << (d.available ? "Yes" : "No");
    if (!d.available && d.lastDonationTime > 0) {
        cout << " (Eligible again in " << getRemainingCooldownDays(d) << " day(s))";
    }
    cout << "\nEligibility verified: " << (d.bloodBankVerified ? "Yes" : "No") << "\n";
}

void updateDonorAvailability(vector<Donor>& donors) {
    if (syncDonorAvailability(donors)) saveDonors(donors);

    int id = readInt("Enter donor ID: ", 1, 1000000000);
    int index = findDonorIndexById(donors, id);

    if (index == -1) {
        cout << "Donor not found.\n";
        return;
    }

    bool makeAvailable = readYesNo("Set donor as available?");
    donors[index].available = makeAvailable;
    if (makeAvailable) {
        donors[index].lastDonationTime = 0; // Manual override clears cooldown timer
    }
    saveDonors(donors);
    cout << "Donor availability updated.\n";
}

void createBloodRequest(vector<BloodRequest>& requests) {
    BloodRequest r;
    r.id = nextRequestId(requests);
    r.patientName = readRequiredText("Patient name: ");
    r.bloodGroup = BLOOD_GROUPS[chooseBloodGroup()];
    r.hospital = readRequiredText("Hospital name: ");
    r.location = chooseLocation();
    r.units = readInt("Required units (1-20): ", 1, 20);

    cout << "\nUrgency:\n1. Normal\n2. High\n3. Critical\n";
    r.urgency = readInt("Choose urgency: ", 1, 3);
    r.status = "PENDING";

    requests.push_back(r);
    saveRequests(requests);
    cout << "\nEmergency request created. Request ID: " << r.id << "\n";
}

void listRequests(const vector<BloodRequest>& requests) {
    if (requests.empty()) {
        cout << "\nNo requests found.\n";
        return;
    }

    cout << "\n================ REQUEST LIST ================\n";
    cout << left << setw(7) << "ID"
         << setw(20) << "Patient"
         << setw(8) << "Blood"
         << setw(12) << "Units"
         << setw(12) << "Urgency"
         << setw(13) << "Location"
         << "Status\n";
    cout << string(85, '-') << "\n";

    for (const BloodRequest& r : requests) {
        cout << left << setw(7) << r.id
             << setw(20) << r.patientName.substr(0, 18)
             << setw(8) << r.bloodGroup
             << setw(12) << (to_string(r.received) + "/" + to_string(r.units))
             << setw(12) << urgencyName(r.urgency)
             << setw(13) << LOCATIONS[r.location]
             << r.status << "\n";
    }
}

void markRequestCompleted(vector<BloodRequest>& requests) {
    int id = readInt("Enter request ID to mark completed: ", 1, 1000000000);
    int index = findRequestIndexById(requests, id);

    if (index == -1) {
        cout << "Request not found.\n";
        return;
    }

    requests[index].status = "COMPLETED";
    saveRequests(requests);
    cout << "Request status updated to COMPLETED.\n";
}

// Filter (availability + compatibility + demo verification), then score.
vector<MatchResult> buildMatches(const vector<Donor>& donors,
                                 const BloodRequest& request,
                                 const RoadGraph& graph) {
    vector<MatchResult> matches;
    for (const Donor& donor : donors) {
        if (!isCompatible(donor.bloodGroup, request.bloodGroup)) continue;
        if (!donor.available) continue;
        if (!donor.bloodBankVerified) continue;

        double distance = graph.shortestDistance(request.location, donor.location);
        if (distance < 0) continue;

        // Illustrative ranking score only; not a medical suitability score.
        double score = max(0.0, 100.0 - distance * 4.0);
        matches.push_back({donor, distance, score});
    }
    if (matches.size() > 1) mergeSort(matches, 0, static_cast<int>(matches.size()) - 1);
    return matches;
}

void printMatches(const BloodRequest& request, const vector<MatchResult>& matches) {
    if (matches.empty()) {
        cout << "\nNo available compatible donors found.\n";
        cout << "Try again later or register more verified donors.\n";
        return;
    }

    cout << "\n========== AVAILABLE COMPATIBLE DONORS ==========\n";
    cout << "Request ID: " << request.id
         << " | Patient: " << request.patientName
         << " | Needed: " << request.bloodGroup
         << " | Units still needed: " << (request.units - request.received)
         << " | Urgency: " << urgencyName(request.urgency)
         << " | At: " << LOCATIONS[request.location] << "\n\n";

    cout << left << setw(6) << "Rank"
         << setw(7) << "ID"
         << setw(18) << "Donor"
         << setw(8) << "Gender"
         << setw(8) << "Blood"
         << setw(13) << "Distance"
         << setw(8) << "Match"
         << "Phone\n";
    cout << string(82, '-') << "\n";

    for (size_t i = 0; i < matches.size(); ++i) {
        const MatchResult& m = matches[i];
        cout << left << setw(6) << (i + 1)
             << setw(7) << m.donor.id
             << setw(18) << m.donor.name.substr(0, 16)
             << setw(8) << m.donor.gender
             << setw(8) << m.donor.bloodGroup
             << setw(13) << fixed << setprecision(1) << m.distanceKm
             << setw(8) << setprecision(0) << m.score
             << m.donor.phone << "\n";
    }
    cout << defaultfloat;

    int remaining = request.units - request.received;
    if (static_cast<int>(matches.size()) < remaining) {
        cout << "\nNote: only " << matches.size() << " eligible donor(s) for "
             << remaining << " unit(s) still needed.\n";
    }
    cout << "\nDonors are listed nearest first. Please confirm everything by phone.\n";
    cout << "Final donor suitability must be confirmed by a blood bank or medical professional.\n";
}

// Every chosen donor covers one unit, is marked unavailable automatically, and starts their
// 90-day (Male) or 120-day (Female) recovery countdown.
void assignDonors(vector<Donor>& donors,
                  vector<BloodRequest>& requests,
                  int requestId,
                  vector<MatchResult> matches) {
    int ri = findRequestIndexById(requests, requestId);
    if (ri == -1 || matches.empty()) return;

    BloodRequest& req = requests[ri];
    if (req.status != "PENDING") {
        cout << "\nThis request is already " << req.status << ". No donor selection needed.\n";
        return;
    }
    if (!readYesNo("\nSelect donor(s) for this request now?")) return;


    while (req.received < req.units && !matches.empty()) {
        cout << "Units still needed: " << (req.units - req.received) << "\n";
        int id = readInt("Enter Donor ID to select (0 to stop): ", 0, 1000000000);
        if (id == 0) break;

        size_t k = 0;
        while (k < matches.size() && matches[k].donor.id != id) ++k;
        if (k == matches.size()) {
            cout << "That donor is not in the list above. Choose an ID from the list.\n";
            continue;
        }

        int di = findDonorIndexById(donors, id);
        if (di == -1) continue;
        donors[di].available = false;
        donors[di].lastDonationTime = static_cast<long long>(time(nullptr));
        req.received++;

        int cooldown = getCooldownDays(donors[di].gender);
        cout << ">> " << donors[di].name << " (" << donors[di].gender << ") selected."
             << " Will automatically become available again in " << cooldown << " days."
             << " Contact: " << donors[di].phone << "\n";
        matches.erase(matches.begin() + static_cast<long>(k));
    }

    if (req.received >= req.units) {
        req.status = "COMPLETED";
        cout << "\nAll " << req.units << " unit(s) covered. Request #" << req.id
             << " marked COMPLETED.\n";
    } else if (req.received > 0) {
        cout << "\nRequest #" << req.id << " stays PENDING: " << req.received << " of "
             << req.units << " unit(s) covered.\n";
    } else {
        cout << "\nNo donor selected. Request #" << req.id << " stays PENDING.\n";
    }
    saveDonors(donors);
    saveRequests(requests);
}

void findMatchingDonors(vector<Donor>& donors,
                        vector<BloodRequest>& requests,
                        const RoadGraph& graph) {
    if (syncDonorAvailability(donors)) saveDonors(donors);

    if (requests.empty()) {
        cout << "\nCreate a blood request first.\n";
        return;
    }

    int requestId = readInt("Enter request ID: ", 1, 1000000000);
    int requestIndex = findRequestIndexById(requests, requestId);

    if (requestIndex == -1) {
        cout << "Request not found.\n";
        return;
    }

    vector<MatchResult> matches = buildMatches(donors, requests[requestIndex], graph);
    printMatches(requests[requestIndex], matches);
    assignDonors(donors, requests, requestId, matches);
}

// Takes the most urgent pending request off the priority queue, shows
// compatible donors, and lets the person select them.
void processNextUrgentRequest(vector<Donor>& donors,
                              vector<BloodRequest>& requests,
                              const RoadGraph& graph) {
    if (syncDonorAvailability(donors)) saveDonors(donors);

    EmergencyPriorityQueue pq;
    for (const BloodRequest& r : requests) {
        if (r.status == "PENDING") pq.push(r);
    }
    if (pq.empty()) {
        cout << "\nNo pending emergency requests.\n";
        return;
    }

    BloodRequest next = pq.pop();
    cout << "\nMost urgent pending request: #" << next.id << " (" << next.patientName
         << ", " << next.bloodGroup << ", " << urgencyName(next.urgency) << ")\n";
    vector<MatchResult> matches = buildMatches(donors, next, graph);
    printMatches(next, matches);
    assignDonors(donors, requests, next.id, matches);
}

void showDashboard(vector<Donor>& donors,
                   const vector<BloodRequest>& requests) {
    if (syncDonorAvailability(donors)) saveDonors(donors);

    int available = 0;
    int verified = 0;
    int pending = 0;
    int completed = 0;

    for (const Donor& d : donors) {
        if (d.available) ++available;
        if (d.bloodBankVerified) ++verified;
    }

    for (const BloodRequest& r : requests) {
        if (r.status == "PENDING") ++pending;
        if (r.status == "COMPLETED") ++completed;
    }

    cout << "\n============== LIFELINK DASHBOARD ==============\n";
    cout << "Total donors              : " << donors.size() << "\n";
    cout << "Currently available       : " << available << "\n";
    cout << "Verified donors          : " << verified << "\n";
    cout << "Total blood requests      : " << requests.size() << "\n";
    cout << "Pending requests          : " << pending << "\n";
    cout << "Completed requests        : " << completed << "\n";
    cout << "================================================\n";
}



// Small built-in checks with hand-computed expected values (no file access).
void runSelfTests() {
    int passed = 0, failed = 0;
    auto check = [&](const string& name, bool ok) {
        cout << (ok ? "  [PASS] " : "  [FAIL] ") << name << "\n";
        ok ? ++passed : ++failed;
    };
    cout << "\n=============== SELF TESTS ===============\n";

    // Linear search
    vector<Donor> ds = {
        {5, "A", "Male", "A+", "1", 0, true, true, 0},
        {9, "B", "Female", "B+", "2", 1, true, true, 0}
    };
    check("Linear search finds existing ID", findDonorIndexById(ds, 9) == 1);
    check("Linear search returns -1 for missing ID", findDonorIndexById(ds, 7) == -1);
    check("Linear search on empty list", findDonorIndexById({}, 1) == -1);

    // Automated recovery cooldown checks
    long long now = static_cast<long long>(time(nullptr));
    vector<Donor> cooldownPool = {
        {1, "M_89d",  "Male",   "O+", "1", 0, false, true, now - 89LL * SECONDS_PER_DAY},
        {2, "M_90d",  "Male",   "O+", "1", 0, false, true, now - 90LL * SECONDS_PER_DAY},
        {3, "F_119d", "Female", "O+", "1", 0, false, true, now - 119LL * SECONDS_PER_DAY},
        {4, "F_120d", "Female", "O+", "1", 0, false, true, now - 120LL * SECONDS_PER_DAY},
    };
    syncDonorAvailability(cooldownPool);
    check("Male stays unavailable at 89 days", !cooldownPool[0].available);
    check("Male auto-available at 90 days", cooldownPool[1].available && cooldownPool[1].lastDonationTime == 0);
    check("Female stays unavailable at 119 days", !cooldownPool[2].available);
    check("Female auto-available at 120 days", cooldownPool[3].available && cooldownPool[3].lastDonationTime == 0);

    // Compatibility table
    int totalPairs = 0;
    for (const string& d : BLOOD_GROUPS)
        for (const string& p : BLOOD_GROUPS)
            if (isCompatible(d, p)) ++totalPairs;
    check("Compatibility table has 27 valid donor->patient pairs", totalPairs == 27);
    check("O- donor is compatible with all 8 groups", [] {
        for (const string& p : BLOOD_GROUPS) if (!isCompatible("O-", p)) return false;
        return true; }());
    check("AB+ patient accepts all 8 groups", [] {
        for (const string& d : BLOOD_GROUPS) if (!isCompatible(d, "AB+")) return false;
        return true; }());
    check("A+ donor cannot give to O- patient", !isCompatible("A+", "O-"));
    check("B- donor can give to B+ patient", isCompatible("B-", "B+"));
    check("AB- donor cannot give to A-", !isCompatible("AB-", "A-"));

    // Dijkstra (hand-checked)
    RoadGraph g;
    vector<int> path;
    check("Dijkstra Mirpur->Farmgate = 8.0", g.shortestPath(0, 3, path) == 8.0);
    check("  path is Mirpur,Kazipara,Agargaon,Farmgate",
          path == vector<int>({0, 1, 2, 3}));
    check("Dijkstra Mirpur->Dhanmondi = 9.5 (via Agargaon)", g.shortestPath(0, 4, path) == 9.5);
    check("Dijkstra Mirpur->Uttara = 7.0 (direct beats 7.5)", g.shortestPath(0, 5, path) == 7.0);
    check("Dijkstra Uttara->Agargaon = 9.0", g.shortestPath(5, 2, path) == 9.0);
    check("Dijkstra same node = 0", g.shortestPath(2, 2, path) == 0.0);

    // Merge sort
    vector<MatchResult> m;
    Donor dummy{1, "x", "Male", "O+", "1", 0, true, true, 0};
    m.push_back({dummy, 10, 60});
    m.push_back({dummy, 5, 80});
    m.push_back({dummy, 8, 60});   // ties with first on score; shorter distance wins
    m.push_back({dummy, 1, 96});
    mergeSort(m, 0, 3);
    check("Merge sort: highest score first", m[0].score == 96 && m[1].score == 80);
    check("Merge sort: tie broken by shorter distance", m[2].distanceKm == 8 && m[3].distanceKm == 10);

    // Heap
    EmergencyPriorityQueue pq;
    pq.push({1, "a", "A+", "h", 0, 1, 1, "PENDING"});
    pq.push({2, "b", "A+", "h", 0, 1, 3, "PENDING"});
    pq.push({3, "c", "A+", "h", 0, 1, 2, "PENDING"});
    pq.push({4, "d", "A+", "h", 0, 1, 3, "PENDING"});
    pq.push({5, "e", "A+", "h", 0, 1, 1, "PENDING"});
    int order[5];
    for (int i = 0; i < 5; ++i) order[i] = pq.pop().id;
    check("Heap order: Critical(2,4), High(3), Normal(1,5), FIFO inside level",
          order[0] == 2 && order[1] == 4 && order[2] == 3 && order[3] == 1 && order[4] == 5);
    check("Heap is empty after popping all", pq.empty());

    // Matching filters
    vector<Donor> pool = {
        {1, "near",        "Male",   "O+", "1", 0, true,  true, 0},
        {2, "far",         "Female", "O-", "2", 5, true,  true, 0},
        {3, "unavailable", "Male",   "O+", "3", 0, false, true, 0},
        {4, "unverified",  "Female", "O+", "4", 0, true,  false, 0},
        {5, "wrong group", "Male",   "A+", "5", 0, true,  true, 0},
    };
    BloodRequest req{1, "p", "O+", "h", 0, 1, 2, "PENDING"};
    vector<MatchResult> res = buildMatches(pool, req, g);
    check("Matching keeps only 2 eligible donors", res.size() == 2);
    check("Matching ranks nearest donor first", !res.empty() && res[0].donor.id == 1);

    cout << "------------------------------------------\n";
    cout << "Passed: " << passed << "  Failed: " << failed << "\n";
}

void showMainMenu() {
    cout << "\n\n";
    cout << "====================================================\n";
    cout << "       LIFELINK - EMERGENCY BLOOD DONOR SYSTEM       \n";
    cout << "====================================================\n";
    cout << " 1. Create Emergency Blood Request\n";
    cout << " 2. Most Urgent Request\n";
    cout << " 3. View Pending Requests\n";
    cout << " 4. Find Matching Donors for a Request\n";
    cout << " 5. Area Distances & Route Finder\n";
    cout << " 6. Update & Register\n";
    cout << " 7. Records & Reports\n";
    cout << " 0. Save and Exit\n";
    cout << "----------------------------------------------------\n";
}

void updateMenu(vector<Donor>& donors, vector<BloodRequest>& requests) {
    while (true) {
        cout << "\n----------------------- EDIT -----------------------\n";
        cout << " 1. Register Donor\n";
        cout << " 2. Update Donor Availability\n";
        cout << " 3. Mark Request as Complete\n";
        cout << " 0.  Back to Main Menu\n";
        cout << "----------------------------------------------------\n";
        int c = readInt("Enter your choice : ", 0, 3);
        if (c == 0) return;
        switch (c) {
            case 1: registerDonor(donors); break;
            case 2: updateDonorAvailability(donors); break;
            case 3: markRequestCompleted(requests); break;
        }
        saveDonors(donors);
        saveRequests(requests);
    }
}

void recordsMenu(vector<Donor>& donors, const vector<BloodRequest>& requests) {
    while (true) {
        cout << "\n--------------------- RECORDS & REPORTS ----------------------\n";
        cout << " 1. View All Donors\n";
        cout << " 2. Search Donor by ID\n";
        cout << " 3. View All Requests\n";
        cout << " 4. View Dashboard & Statistics\n";
        cout << " 0.  Back to Main Menu\n";
        cout << "----------------------------------------------------\n";
        int c = readInt("Enter your choice : ", 0, 4);
        if (c == 0) return;
        switch (c) {
            case 1: listDonors(donors); break;
            case 2: searchDonor(donors); break;
            case 3: listRequests(requests); break;
            case 4: showDashboard(donors, requests); break;
        }
    }
}

int main() {
    vector<Donor> donors;
    vector<BloodRequest> requests;
    RoadGraph roadGraph;

    loadDonors(donors);
    loadRequests(requests);

    cout << "Welcome to LifeLink - Emergency Blood Donor Search & Prioritization System\n";
    cout << "Loaded " << donors.size() << " donor(s) and "
         << requests.size() << " request(s).\n";
    cout << "Note: final donor eligibility must be confirmed by a blood bank or medical professional.\n";

    while (true) {
        showMainMenu();
        // 90 and 99 are hidden developer options (starter records, self-tests).
        int choice = readInt("Enter your choice: ", 0, 99);

        switch (choice) {
            case 1: createBloodRequest(requests); saveRequests(requests); break;
            case 2: processNextUrgentRequest(donors, requests, roadGraph); break;
            case 3: showEmergencyQueue(requests); break;
            case 4: findMatchingDonors(donors, requests, roadGraph); break;
            case 5:
                roadGraph.showLocations();
                if (readYesNo("\nFind a route between two areas?")) roadGraph.routeQuery();
                break;
            case 6: updateMenu(donors, requests); break;
            case 7: recordsMenu(donors, requests); break;
            case 99: runSelfTests(); break;
            case 0:
                saveDonors(donors);
                saveRequests(requests);
                cout << "\nData saved. Thank you for using LifeLink!\n";
                return 0;
            default:
                cout << "Please choose a number from the menu.\n";
        }
    }
}