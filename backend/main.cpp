#include <iostream>
#include <string>
#include <vector>
#include <mutex>
#include <ctime>
#include <sstream>
#include <iomanip>
#include <stdexcept>
#include "httplib.h"
#include <nlohmann/json.hpp>
#include "sqlite3.h"

using json = nlohmann::json;
using namespace std;

class Database {
private:
    sqlite3* db = nullptr;
    mutex dbMutex;

    void execute(const string& sql) {
        char* error = nullptr;
        if (sqlite3_exec(db, sql.c_str(), nullptr, nullptr, &error) != SQLITE_OK) {
            string message = error ? error : "Unknown database error";
            sqlite3_free(error);
            throw runtime_error(message);
        }
    }

public:
    Database() {
        if (sqlite3_open("pharmatrack.db", &db) != SQLITE_OK) {
            throw runtime_error("Could not open SQLite database");
        }

        execute("PRAGMA foreign_keys = ON;");
        execute(R"(
            CREATE TABLE IF NOT EXISTS batches (
                id INTEGER PRIMARY KEY AUTOINCREMENT,
                batch_code TEXT UNIQUE NOT NULL,
                medicine TEXT NOT NULL,
                manufacture_date TEXT NOT NULL,
                expiry_date TEXT NOT NULL,
                quantity INTEGER NOT NULL,
                supplier TEXT NOT NULL,
                quality TEXT NOT NULL DEFAULT 'Pending',
                distributed INTEGER NOT NULL DEFAULT 0
            );
        )");
        execute(R"(
            CREATE TABLE IF NOT EXISTS distributions (
                id INTEGER PRIMARY KEY AUTOINCREMENT,
                batch_code TEXT NOT NULL,
                destination TEXT NOT NULL,
                units INTEGER NOT NULL,
                distribution_date TEXT NOT NULL,
                FOREIGN KEY(batch_code) REFERENCES batches(batch_code)
            );
        )");
    }

    ~Database() {
        if (db) sqlite3_close(db);
    }

    json getBatches() {
        lock_guard<mutex> lock(dbMutex);
        sqlite3_stmt* stmt = nullptr;
        const char* sql =
            "SELECT batch_code, medicine, manufacture_date, expiry_date, quantity, "
            "supplier, quality, distributed FROM batches ORDER BY id DESC";
        if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK)
            throw runtime_error(sqlite3_errmsg(db));

        json result = json::array();
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            int quantity = sqlite3_column_int(stmt, 4);
            int distributed = sqlite3_column_int(stmt, 7);
            result.push_back({
                {"batch_code", reinterpret_cast<const char*>(sqlite3_column_text(stmt, 0))},
                {"medicine", reinterpret_cast<const char*>(sqlite3_column_text(stmt, 1))},
                {"manufacture_date", reinterpret_cast<const char*>(sqlite3_column_text(stmt, 2))},
                {"expiry_date", reinterpret_cast<const char*>(sqlite3_column_text(stmt, 3))},
                {"quantity", quantity},
                {"available", quantity - distributed},
                {"supplier", reinterpret_cast<const char*>(sqlite3_column_text(stmt, 5))},
                {"quality", reinterpret_cast<const char*>(sqlite3_column_text(stmt, 6))},
                {"distributed", distributed}
            });
        }
        sqlite3_finalize(stmt);
        return result;
    }

    void addBatch(const json& item) {
        lock_guard<mutex> lock(dbMutex);
        sqlite3_stmt* stmt = nullptr;
        const char* sql =
            "INSERT INTO batches(batch_code, medicine, manufacture_date, expiry_date, quantity, supplier) "
            "VALUES(?,?,?,?,?,?)";
        if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK)
            throw runtime_error(sqlite3_errmsg(db));

        string code = item.at("batch_code").get<string>();
        string medicine = item.at("medicine").get<string>();
        string manufacture = item.at("manufacture_date").get<string>();
        string expiry = item.at("expiry_date").get<string>();
        int quantity = item.at("quantity").get<int>();
        string supplier = item.at("supplier").get<string>();

        sqlite3_bind_text(stmt, 1, code.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 2, medicine.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 3, manufacture.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 4, expiry.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_int(stmt, 5, quantity);
        sqlite3_bind_text(stmt, 6, supplier.c_str(), -1, SQLITE_TRANSIENT);

        if (sqlite3_step(stmt) != SQLITE_DONE) {
            string error = sqlite3_errmsg(db);
            sqlite3_finalize(stmt);
            throw runtime_error(error);
        }
        sqlite3_finalize(stmt);
    }

    void updateQuality(const string& code, const string& quality) {
        lock_guard<mutex> lock(dbMutex);
        sqlite3_stmt* stmt = nullptr;
        const char* sql = "UPDATE batches SET quality=? WHERE batch_code=?";
        sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr);
        sqlite3_bind_text(stmt, 1, quality.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 2, code.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_step(stmt);
        int changed = sqlite3_changes(db);
        sqlite3_finalize(stmt);
        if (changed == 0) throw runtime_error("Batch not found");
    }

    void distribute(const string& code, const string& destination, int units) {
        lock_guard<mutex> lock(dbMutex);
        sqlite3_exec(db, "BEGIN TRANSACTION", nullptr, nullptr, nullptr);

        sqlite3_stmt* check = nullptr;
        sqlite3_prepare_v2(db,
            "SELECT quantity, distributed, quality FROM batches WHERE batch_code=?",
            -1, &check, nullptr);
        sqlite3_bind_text(check, 1, code.c_str(), -1, SQLITE_TRANSIENT);

        if (sqlite3_step(check) != SQLITE_ROW) {
            sqlite3_finalize(check);
            sqlite3_exec(db, "ROLLBACK", nullptr, nullptr, nullptr);
            throw runtime_error("Batch not found");
        }
        int quantity = sqlite3_column_int(check, 0);
        int distributed = sqlite3_column_int(check, 1);
        string quality = reinterpret_cast<const char*>(sqlite3_column_text(check, 2));
        sqlite3_finalize(check);

        if (quality != "Passed") {
            sqlite3_exec(db, "ROLLBACK", nullptr, nullptr, nullptr);
            throw runtime_error("Only quality-passed batches can be distributed");
        }
        if (units <= 0 || units > quantity - distributed) {
            sqlite3_exec(db, "ROLLBACK", nullptr, nullptr, nullptr);
            throw runtime_error("Enter a valid quantity within available stock");
        }

        sqlite3_stmt* update = nullptr;
        sqlite3_prepare_v2(db,
            "UPDATE batches SET distributed=distributed+? WHERE batch_code=?",
            -1, &update, nullptr);
        sqlite3_bind_int(update, 1, units);
        sqlite3_bind_text(update, 2, code.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_step(update);
        sqlite3_finalize(update);

        time_t now = time(nullptr);
        tm localTime{};
#ifdef _WIN32
        localtime_s(&localTime, &now);
#else
        localtime_r(&now, &localTime);
#endif
        ostringstream date;
        date << put_time(&localTime, "%Y-%m-%d");

        sqlite3_stmt* insert = nullptr;
        sqlite3_prepare_v2(db,
            "INSERT INTO distributions(batch_code,destination,units,distribution_date) VALUES(?,?,?,?)",
            -1, &insert, nullptr);
        sqlite3_bind_text(insert, 1, code.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(insert, 2, destination.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_int(insert, 3, units);
        sqlite3_bind_text(insert, 4, date.str().c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_step(insert);
        sqlite3_finalize(insert);

        sqlite3_exec(db, "COMMIT", nullptr, nullptr, nullptr);
    }

    json getDistributions() {
        lock_guard<mutex> lock(dbMutex);
        sqlite3_stmt* stmt = nullptr;
        sqlite3_prepare_v2(db,
            "SELECT distribution_date,batch_code,destination,units FROM distributions ORDER BY id DESC",
            -1, &stmt, nullptr);
        json result = json::array();
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            result.push_back({
                {"date", reinterpret_cast<const char*>(sqlite3_column_text(stmt, 0))},
                {"batch_code", reinterpret_cast<const char*>(sqlite3_column_text(stmt, 1))},
                {"destination", reinterpret_cast<const char*>(sqlite3_column_text(stmt, 2))},
                {"units", sqlite3_column_int(stmt, 3)}
            });
        }
        sqlite3_finalize(stmt);
        return result;
    }

    json dashboard() {
        json batches = getBatches();
        int total = (int)batches.size(), passed = 0, attention = 0, units = 0;
        for (const auto& b : batches) {
            if (b["quality"] == "Passed") passed++;
            else attention++;
            units += b["distributed"].get<int>();
        }
        return {
            {"total_batches", total},
            {"quality_passed", passed},
            {"needs_attention", attention},
            {"units_distributed", units},
            {"batches", batches}
        };
    }

    string csvReport() {
        json batches = getBatches();
        ostringstream out;
        out << "Batch Code,Medicine,Manufacture Date,Expiry Date,Quantity,Available,Supplier,Quality,Distributed\n";
        for (const auto& b : batches) {
            out << b["batch_code"] << "," << b["medicine"] << ","
                << b["manufacture_date"] << "," << b["expiry_date"] << ","
                << b["quantity"] << "," << b["available"] << ","
                << b["supplier"] << "," << b["quality"] << ","
                << b["distributed"] << "\n";
        }
        return out.str();
    }
};

int main() {
    try {
        Database database;
        httplib::Server server;

        auto cors = [](httplib::Response& res) {
            res.set_header("Access-Control-Allow-Origin", "*");
            res.set_header("Access-Control-Allow-Methods", "GET, POST, OPTIONS");
            res.set_header("Access-Control-Allow-Headers", "Content-Type");
        };

        server.Options(R"(.*)", [cors](const httplib::Request&, httplib::Response& res) {
            cors(res);
            res.status = 204;
        });

        server.Get("/api/health", [cors](const httplib::Request&, httplib::Response& res) {
            cors(res);
            res.set_content(R"({"status":"running","backend":"C++"})", "application/json");
        });

        server.Get("/api/dashboard", [&database, cors](const httplib::Request&, httplib::Response& res) {
            try { cors(res); res.set_content(database.dashboard().dump(), "application/json"); }
            catch (const exception& e) { cors(res); res.status = 500; res.set_content(json{{"error",e.what()}}.dump(),"application/json"); }
        });

        server.Get("/api/batches", [&database, cors](const httplib::Request&, httplib::Response& res) {
            try { cors(res); res.set_content(database.getBatches().dump(), "application/json"); }
            catch (const exception& e) { cors(res); res.status = 500; res.set_content(json{{"error",e.what()}}.dump(),"application/json"); }
        });

        server.Post("/api/batches", [&database, cors](const httplib::Request& req, httplib::Response& res) {
            try {
                auto body = json::parse(req.body);
                for (string key : {"batch_code","medicine","manufacture_date","expiry_date","quantity","supplier"})
                    if (!body.contains(key)) throw runtime_error("Missing field: " + key);
                if (body["quantity"].get<int>() <= 0) throw runtime_error("Quantity must be greater than zero");
                database.addBatch(body);
                cors(res); res.status = 201; res.set_content(R"({"message":"Batch registered successfully"})","application/json");
            } catch (const exception& e) {
                cors(res); res.status = 400; res.set_content(json{{"error",e.what()}}.dump(),"application/json");
            }
        });

        server.Post("/api/quality", [&database, cors](const httplib::Request& req, httplib::Response& res) {
            try {
                auto body = json::parse(req.body);
                string quality = body.at("quality").get<string>();
                if (quality != "Passed" && quality != "Failed" && quality != "Pending")
                    throw runtime_error("Quality must be Passed, Failed or Pending");
                database.updateQuality(body.at("batch_code").get<string>(), quality);
                cors(res); res.set_content(R"({"message":"Quality status updated"})","application/json");
            } catch (const exception& e) {
                cors(res); res.status = 400; res.set_content(json{{"error",e.what()}}.dump(),"application/json");
            }
        });

        server.Post("/api/distributions", [&database, cors](const httplib::Request& req, httplib::Response& res) {
            try {
                auto body = json::parse(req.body);
                database.distribute(body.at("batch_code").get<string>(),
                    body.at("destination").get<string>(), body.at("units").get<int>());
                cors(res); res.set_content(R"({"message":"Distribution recorded successfully"})","application/json");
            } catch (const exception& e) {
                cors(res); res.status = 400; res.set_content(json{{"error",e.what()}}.dump(),"application/json");
            }
        });

        server.Get("/api/distributions", [&database, cors](const httplib::Request&, httplib::Response& res) {
            try { cors(res); res.set_content(database.getDistributions().dump(),"application/json"); }
            catch (const exception& e) { cors(res); res.status=500; res.set_content(json{{"error",e.what()}}.dump(),"application/json"); }
        });

        server.Get("/api/reports.csv", [&database, cors](const httplib::Request&, httplib::Response& res) {
            try {
                cors(res);
                res.set_header("Content-Disposition", "attachment; filename=pharmatrack-report.csv");
                res.set_content(database.csvReport(), "text/csv");
            } catch (const exception& e) { cors(res); res.status=500; res.set_content(e.what(),"text/plain"); }
        });

        cout << "PharmaTrack C++ backend running at http://localhost:8080" << endl;
        server.listen("0.0.0.0", 8080);
    } catch (const exception& e) {
        cerr << "Startup error: " << e.what() << endl;
        return 1;
    }
    return 0;
}
