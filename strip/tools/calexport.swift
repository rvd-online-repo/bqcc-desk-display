// calexport: write events from macOS Calendar (any account: iCloud, Exchange, Google…) to an .ics file.
//
//   calexport --list
//   calexport --out ~/strip-calendar.ics [--calendars "Calendar,Work"] [--days 3]
//
// EventKit already expands recurring events, so every occurrence is written as a
// plain VEVENT with UTC times. Declined and cancelled meetings are skipped.
// Needs Calendar access (macOS asks once, for the app that runs this tool).
import EventKit
import Foundation

let args = CommandLine.arguments
func arg(_ name: String) -> String? {
    guard let i = args.firstIndex(of: name), i + 1 < args.count else { return nil }
    return args[i + 1]
}

let store = EKEventStore()
let sem = DispatchSemaphore(value: 0)
var granted = false
store.requestFullAccessToEvents { ok, err in
    granted = ok
    if let err = err { FileHandle.standardError.write("access error: \(err.localizedDescription)\n".data(using: .utf8)!) }
    sem.signal()
}
sem.wait()
guard granted else {
    FileHandle.standardError.write("No Calendar access. Allow it in System Settings → Privacy & Security → Calendars.\n".data(using: .utf8)!)
    exit(2)
}

let cal = Calendar.current
let startOfToday = cal.startOfDay(for: Date())
let days = Int(arg("--days") ?? "3") ?? 3
let windowEnd = cal.date(byAdding: .day, value: days, to: startOfToday)!
let all = store.calendars(for: .event)

func hex(_ c: CGColor?) -> String {
    guard let c = c, let comps = c.converted(to: CGColorSpace(name: CGColorSpace.sRGB)!, intent: .defaultIntent, options: nil)?.components, comps.count >= 3 else { return "#0A84FF" }
    return String(format: "#%02X%02X%02X", Int(comps[0] * 255), Int(comps[1] * 255), Int(comps[2] * 255))
}

if args.contains("--list") {
    let pred = store.predicateForEvents(withStart: startOfToday, end: windowEnd, calendars: all)
    let events = store.events(matching: pred)
    print(String(format: "%-34@ %-24@ %-12@ %@", "CALENDAR" as NSString, "ACCOUNT" as NSString, "COLOR" as NSString, "EVENTS (next \(days) days)" as NSString))
    for c in all.sorted(by: { $0.source.title < $1.source.title }) {
        let n = events.filter { $0.calendar.calendarIdentifier == c.calendarIdentifier }.count
        print(String(format: "%-34@ %-24@ %-12@ %d", c.title as NSString, c.source.title as NSString, hex(c.cgColor) as NSString, n))
    }
    exit(0)
}

guard let outPath = arg("--out") else {
    print("usage: calexport --list | --out FILE.ics [--calendars \"A,B\"] [--days N]")
    exit(1)
}
let wanted = arg("--calendars")?.split(separator: ",").map { $0.trimmingCharacters(in: .whitespaces) }
let chosen = wanted == nil ? all : all.filter { wanted!.contains($0.title) }
if chosen.isEmpty {
    FileHandle.standardError.write("No matching calendars; run --list to see names.\n".data(using: .utf8)!)
    exit(1)
}

func esc(_ s: String) -> String {
    s.replacingOccurrences(of: "\\", with: "\\\\")
     .replacingOccurrences(of: ";", with: "\\;")
     .replacingOccurrences(of: ",", with: "\\,")
     .replacingOccurrences(of: "\r\n", with: "\\n")
     .replacingOccurrences(of: "\n", with: "\\n")
}

let utc = DateFormatter()
utc.locale = Locale(identifier: "en_US_POSIX")
utc.timeZone = TimeZone(identifier: "UTC")
utc.dateFormat = "yyyyMMdd'T'HHmmss'Z'"
let dateOnly = DateFormatter()
dateOnly.locale = Locale(identifier: "en_US_POSIX")
dateOnly.timeZone = cal.timeZone
dateOnly.dateFormat = "yyyyMMdd"

var out = "BEGIN:VCALENDAR\r\nVERSION:2.0\r\nPRODID:-//desk-strip//calexport//EN\r\n"
let pred = store.predicateForEvents(withStart: startOfToday, end: windowEnd, calendars: chosen)
var written = 0
for e in store.events(matching: pred) {
    if e.status == .canceled { continue }
    if let me = e.attendees?.first(where: { $0.isCurrentUser }), me.participantStatus == .declined { continue }
    let busy: String
    switch e.availability {
    case .free: busy = "FREE"
    case .tentative: busy = "TENTATIVE"
    case .unavailable: busy = "OOF"
    default: busy = "BUSY"
    }
    if busy == "FREE" { continue }
    out += "BEGIN:VEVENT\r\n"
    out += "UID:\(esc((e.calendarItemExternalIdentifier ?? e.eventIdentifier ?? UUID().uuidString)))-\(Int(e.startDate.timeIntervalSince1970))\r\n"
    if e.isAllDay {
        out += "DTSTART;VALUE=DATE:\(dateOnly.string(from: e.startDate))\r\n"
        out += "DTEND;VALUE=DATE:\(dateOnly.string(from: e.endDate.addingTimeInterval(1)))\r\n"
    } else {
        out += "DTSTART:\(utc.string(from: e.startDate))\r\n"
        out += "DTEND:\(utc.string(from: e.endDate))\r\n"
    }
    out += "SUMMARY:\(esc(e.title ?? ""))\r\n"
    out += "X-MICROSOFT-CDO-BUSYSTATUS:\(busy)\r\n"
    out += "END:VEVENT\r\n"
    written += 1
}
out += "END:VCALENDAR\r\n"

// Write atomically so the strip never reads a half-written file.
let url = URL(fileURLWithPath: (outPath as NSString).expandingTildeInPath)
do {
    try out.data(using: .utf8)!.write(to: url, options: [.atomic])
    try FileManager.default.setAttributes([.posixPermissions: 0o600], ofItemAtPath: url.path)
} catch {
    FileHandle.standardError.write("write failed: \(error.localizedDescription)\n".data(using: .utf8)!)
    exit(1)
}
print("wrote \(written) events from \(chosen.count) calendar(s) to \(url.path)")
