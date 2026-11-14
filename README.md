
# LifeLink a Smart Emergency Blood Donor Management System

LifeLink is a dependency-free C++17 console application designed to match compatible blood donors with urgent hospital requests across Dhaka. Built around core Data Structures and Algorithms, it prioritizes critical emergencies, calculates shortest road distances between city zones, and automates post-donation recovery cooldowns.

### Key Features
* **Emergency Triage (Custom Max-Heap):** Prioritizes pending blood requests by medical urgency (`CRITICAL` > `HIGH` > `NORMAL`) with FIFO ordering within the same severity tier.
* **Shortest-Path Routing (Dijkstra's Algorithm):** Models road networks across local areas (Mirpur, Kazipara, Agargaon, Farmgate, Dhanmondi, Uttara) to find nearest donors and optimal routes[cite: 1].
* **Compatibility & Match Ranking (Merge Sort):** Filters donors by ABO/Rh blood compatibility, verification status, and availability, then ranks matches by proximity score.
* **Persistent Storage & Built-in Unit Tests:** Saves donor and request records locally in plain-text databases and includes an integrated self-test suite (`option 99`) to verify algorithm correctness.
* **Automated Recovery Cooldowns:** Automatically marks donors unavailable upon selection and restores eligibility after **90 days for male donors** and **120 days for female donors** using `<ctime>` timestamp tracking.

> **Disclaimer:** This is an educational prototype and does not make medical decisions. Actual transfusion compatibility, donor eligibility, and crossmatching must be verified by qualified medical professionals.
