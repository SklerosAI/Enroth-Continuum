import Foundation

/** The title-locked helpers Atlas can launch without mixing campaign profiles. */
enum GameBuild: String {
    case mm6
    case mm8
    case fork = "mm7"
    case upstream = "openenroth"

    var helperName: String {
        switch self {
        case .mm6: return "MM6"
        case .mm8: return "MM8"
        case .fork: return "MM7"
        case .upstream: return "OpenEnroth"
        }
    }

    var displayName: String {
        switch self {
        case .mm6: return "MM6"
        case .mm8: return "MM8"
        case .fork: return "MM7"
        case .upstream: return "upstream OpenEnroth"
        }
    }

    var dataTitle: String {
        switch self {
        case .mm6: return "mm6"
        case .mm8: return "mm8"
        case .fork, .upstream: return "mm7"
        }
    }

    var supportsRecording: Bool { self != .upstream }

    var creationPartySize: Int { self == .mm8 ? 1 : 4 }

    var creationPointPoolRange: ClosedRange<Int> {
        (10 * creationPartySize)...(200 * creationPartySize)
    }

    var defaultCreationPointPool: Int {
        max(self == .mm8 ? 15 : 50, creationPointPoolRange.lowerBound)
    }

    private var creationBudgetKey: String { "mods.\(rawValue).creationPointPool" }

    func savedCreationPointPool(in defaults: UserDefaults) -> Int? {
        let points = defaults.integer(forKey: creationBudgetKey)
        return self != .upstream && creationPointPoolRange.contains(points) ? points : nil
    }

    @discardableResult
    func saveCreationPointPool(_ points: Int?, in defaults: UserDefaults) -> Bool {
        guard self != .upstream else { return false }
        if let points {
            guard creationPointPoolRange.contains(points) else { return false }
            defaults.set(points, forKey: creationBudgetKey)
        } else {
            defaults.removeObject(forKey: creationBudgetKey)
        }
        return true
    }

    func bundledHelperExecutable(in app: URL) -> URL {
        app.appendingPathComponent("Contents/Helpers/\(helperName).app/Contents/MacOS/\(helperName)")
    }

    /** Resolves an embedded helper first; upstream can instead use a single separate system installation. */
    func helperExecutable(in app: URL, externalUpstreamApp: URL? = nil) -> URL {
        let bundled = bundledHelperExecutable(in: app)
        guard self == .upstream, !FileManager.default.isExecutableFile(atPath: bundled.path) else { return bundled }
        let upstreamApp = externalUpstreamApp ?? URL(fileURLWithPath: "/Applications/OpenEnroth.app", isDirectory: true)
        return upstreamApp.appendingPathComponent("Contents/MacOS/OpenEnroth")
    }

    func isAvailable(in app: URL, externalUpstreamApp: URL? = nil) -> Bool {
        FileManager.default.isExecutableFile(atPath: helperExecutable(in: app, externalUpstreamApp: externalUpstreamApp).path)
    }

    /**
     * Profile folder for this build. Upstream never shares the fork's profile, since its saves and
     * config would mix with the fork's.
     *
     * @param environment               Process environment, for the fork's visible-gate override.
     * @param supportPath               Atlas's Application Support folder.
     * @return                          The profile folder, or nil when the fork's override is invalid.
     */
    func profilePath(environment: [String: String], supportPath: URL) -> URL? {
        switch self {
        case .mm6: return supportPath.appendingPathComponent("Profiles/MM6-Atlas", isDirectory: true)
        case .mm8: return supportPath.appendingPathComponent("Profiles/MM8-Atlas", isDirectory: true)
        case .fork: return MM7ProfilePath.resolve(environment: environment, supportPath: supportPath)
        case .upstream: return supportPath.appendingPathComponent("Profiles/MM7-OpenEnroth", isDirectory: true)
        }
    }

    /** Config file the MM8 helper reads from its profile folder. */
    static let mm8ConfigName = "enroth-continuum-mm8.ini"

    /**
     * MM8 gameplay options Atlas owns, written into the profile's `[gameplay]` section before each launch.
     *
     * @param monstersBlockingShots     Whether monsters' shots pass through their allies indoors.
     * @return                          Config keys and values, in order.
     */
    static func mm8GameplayConfig(monstersBlockingShots: Bool) -> [(key: String, value: String)] {
        [("fix_mm8_monsters_blocking_shots", monstersBlockingShots ? "true" : "false")]
    }

    /**
     * Sets keys in one section of a helper's ini and keeps every other line. A missing key goes after the last entry
     * of its section, and a missing section goes at the end.
     *
     * @param values                    Keys and values to set.
     * @param section                   Section name, without brackets.
     * @param contents                  Current ini text, empty for a new file.
     * @return                          The updated ini text.
     */
    static func settingConfigValues(_ values: [(key: String, value: String)], section: String, in contents: String) -> String {
        var lines = contents.components(separatedBy: "\n")
        if lines.last == "" { lines.removeLast() }
        var found = Set<String>()
        var insertion: Int?
        var inSection = false
        for index in lines.indices {
            let trimmed = lines[index].trimmingCharacters(in: .whitespaces)
            if trimmed.hasPrefix("[") && trimmed.hasSuffix("]") {
                inSection = trimmed == "[\(section)]"
                if inSection { insertion = index + 1 }
                continue
            }
            guard inSection, !trimmed.isEmpty else { continue }
            let key = trimmed.split(separator: "=", maxSplits: 1).first?.trimmingCharacters(in: .whitespaces)
            if let entry = values.first(where: { $0.key == key }) {
                lines[index] = "\(entry.key) = \(entry.value)"
                found.insert(entry.key)
            }
            insertion = index + 1
        }
        let missing = values.filter { !found.contains($0.key) }.map { "\($0.key) = \($0.value)" }
        if let insertion {
            lines.insert(contentsOf: missing, at: insertion)
        } else if !missing.isEmpty {
            if let last = lines.last, !last.isEmpty { lines.append("") }
            lines.append("[\(section)]")
            lines.append(contentsOf: missing)
        }
        return lines.joined(separator: "\n") + "\n"
    }

    /** Upstream OpenEnroth plays MM7 only and has no `--game` option. */
    func arguments(dataPath: URL, profilePath: URL, worldTextureScale: Int? = nil, spriteScale: Int? = nil, renderScale: Int? = nil) -> [String] {
        var arguments: [String]
        switch self {
        case .mm6: arguments = ["--game", "mm6", "--data-path", dataPath.path, "--user-path", profilePath.path]
        case .mm8: arguments = ["--game", "mm8", "--data-path", dataPath.path, "--user-path", profilePath.path]
        case .fork: arguments = ["--game", "mm7", "--data-path", dataPath.path, "--user-path", profilePath.path]
        case .upstream: arguments = ["--data-path", dataPath.path, "--user-path", profilePath.path]
        }
        if self != .upstream, let worldTextureScale { arguments += ["--world-texture-scale", String(worldTextureScale)] }
        // Legacy helpers already infer the same sprite scale as world scale and need no new option.
        if self != .upstream, let spriteScale, spriteScale != worldTextureScale {
            arguments += ["--sprite-scale", String(spriteScale)]
        }
        if self != .upstream, let renderScale { arguments += ["--render-scale", String(renderScale)] }
        return arguments
    }

    /**
     * Child environment for the helper.
     *
     * @param base                      Atlas's own environment.
     * @param modRoot                   Private mods folder when Private mods is on, else nil.
     * @param vendorRefresh             Whether this title's saved vendor choice asks for fresh stock on entry. MM7
     *                                  applies it only together with Private mods.
     * @param allArtifactsStorage       Whether Private mods asks for collection-based artifact eligibility and storage support.
     * @param chestReroll               Legacy MM7 chest choice, merged into Fortune's Turn.
     * @param monsterLootReroll          MM7 Fortune's Turn choice, including chest and non-chest rerolls.
     * @param dragoonClass              Whether Private mods enables the MM7 Dragoon class.
     * @param mm6AllArtifacts           Whether MM6's saved choice asks for the All Artifacts mod. Only MM6 reads it.
     * @param mm6ChestReroll            Legacy MM6 chest choice, merged into Fortune's Turn. Only MM6 reads it.
     * @param mm6MonsterLootReroll      MM6 Fortune's Turn choice, including chest reroll. Only MM6 reads it.
     * @param mm8EnhancedMinotaur       Enables MM8's saved enhanced Minotaur class forms.
     * @param mm8VendorRefresh          MM8's independent vendor-entry refresh choice.
     * @param mm8HorseshoeSkillPoints    MM8's default-enabled horseshoe reward choice.
     * @param creationPointPool         Optional whole-point budget for the complete creation party.
     * @param horseshoeSkillPoints      MM6 or MM7's default-enabled horseshoe skill-point choice. MM8 ignores it.
     * @return                          The environment to launch the helper with.
     */
    func environment(base: [String: String], modRoot: URL?, vendorRefresh: Bool,
                     allArtifactsStorage: Bool, chestReroll: Bool, monsterLootReroll: Bool,
                     dragoonClass: Bool, mm6AllArtifacts: Bool = false,
                     mm6ChestReroll: Bool = false, mm6MonsterLootReroll: Bool = false,
                     minotaurCleric: Bool = false, mm8FortunesTurn: Bool = false,
                     mm8VendorRefresh: Bool = false, mm8HorseshoeSkillPoints: Bool = true,
                     mm8EnhancedMinotaur: Bool = false, mm8MinotaurDefaultDark: Bool = false,
                     mm8AllArtifacts: Bool = false, mm8Storage: Bool = false, mm8DragoonClass: Bool = false,
                     mm8PrivatePortraits: Bool = false, mm8ArmorOverrides: Bool = false,
                     mm8ModRoot: URL? = nil, creationPointPool: Int? = nil,
                     horseshoeSkillPoints: Bool = true) -> [String: String] {
        var environment = base
        environment.removeValue(forKey: "ENROTH_MM6_HORSESHOE_SKILL_POINTS")
        environment.removeValue(forKey: "ENROTH_MM7_HORSESHOE_SKILL_POINTS")
        environment.removeValue(forKey: "ENROTH_RECORDING_PATH")
        environment.removeValue(forKey: "ENROTH_CREATION_POINT_POOL")
        if self != .upstream, let creationPointPool, creationPointPoolRange.contains(creationPointPool) {
            environment["ENROTH_CREATION_POINT_POOL"] = String(creationPointPool)
        }
        if self == .mm8 {
            for key in Array(environment.keys) where key.hasPrefix("ENROTH_MM6_") || key.hasPrefix("ENROTH_MM7_") || key.hasPrefix("ENROTH_MINOTAUR_") {
                environment.removeValue(forKey: key)
            }
            for key in ["OPENENROTH_MM6_PATH", "OPENENROTH_MM7_PATH", "ENROTH_CONTINUUM_MM7_PATH", "ENROTH_MM8_MOD_DIR", "ENROTH_MM8_MM7_DATA"] {
                environment.removeValue(forKey: key)
            }
            environment["ENROTH_MM8_DRAGOON_CLASS"] = mm8DragoonClass ? "1" : "0"
            environment["ENROTH_MM8_PRIVATE_PORTRAITS"] = mm8PrivatePortraits ? "1" : "0"
            environment["ENROTH_MM8_ARMOR_OVERRIDES"] = mm8ArmorOverrides ? "1" : "0"
            if let mm8ModRoot, mm8PrivatePortraits || mm8ArmorOverrides {
                environment["ENROTH_MM8_MOD_DIR"] = mm8ModRoot.path
            }
            environment["ENROTH_MM8_ALL_ARTIFACTS"] = mm8AllArtifacts ? "1" : "0"
            environment["ENROTH_MM8_STORAGE"] = mm8Storage ? "1" : "0"
            environment["ENROTH_MM8_CHEST_REROLL"] = mm8FortunesTurn ? "1" : "0"
            environment["ENROTH_MM8_MONSTER_LOOT_REROLL"] = mm8FortunesTurn ? "1" : "0"
            environment["ENROTH_MM8_ENHANCED_MINOTAUR"] = mm8EnhancedMinotaur ? "1" : "0"
            environment["ENROTH_MM8_MINOTAUR_DEFAULT_PATH"] = mm8MinotaurDefaultDark ? "dark" : "light"
            environment["ENROTH_MM8_VENDOR_REFRESH_ON_ENTRY"] = mm8VendorRefresh ? "1" : "0"
            environment["ENROTH_MM8_HORSESHOE_SKILL_POINT_CHOICE"] = mm8HorseshoeSkillPoints ? "1" : "0"
            return environment
        }
        for key in Array(environment.keys) where key.hasPrefix("ENROTH_MM8_") {
            environment.removeValue(forKey: key)
        }
        environment.removeValue(forKey: "OPENENROTH_MM8_PATH")
        for key in ["ENROTH_MM6_MINOTAUR_CLERIC", "ENROTH_MM7_MINOTAUR_CLERIC", "ENROTH_MM7_MINOTAUR_ICONS", "ENROTH_MINOTAUR_MM8_DATA"] {
            environment.removeValue(forKey: key)
        }
        environment.removeValue(forKey: "ENROTH_MM7_MOD_DIR")
        environment.removeValue(forKey: "ENROTH_MM7_ALL_ARTIFACTS_STORAGE")
        environment.removeValue(forKey: "ENROTH_MM7_CHEST_REROLL")
        environment.removeValue(forKey: "ENROTH_MM7_MONSTER_LOOT_REROLL")
        environment.removeValue(forKey: "ENROTH_MM7_DRAGOON_CLASS")
        for key in ["ENROTH_MM6_VENDOR_REFRESH_ON_ENTRY", "ENROTH_MM6_ALL_ARTIFACTS",
                    "ENROTH_MM6_CHEST_REROLL", "ENROTH_MM6_MONSTER_LOOT_REROLL", "ENROTH_MM6_MINOTAUR_ICONS",
                    "ENROTH_MM6_ARCOMAGE_MM7_DATA"] {
            environment.removeValue(forKey: key)
        }
        switch self {
        case .mm8: return environment
        case .mm6:
            environment["ENROTH_MM6_HORSESHOE_SKILL_POINTS"] = horseshoeSkillPoints ? "1" : "0"
            environment["ENROTH_MM6_MINOTAUR_CLERIC"] = minotaurCleric ? "1" : "0"
            environment["ENROTH_MM6_VENDOR_REFRESH_ON_ENTRY"] = vendorRefresh ? "1" : "0"
            environment["ENROTH_MM6_ALL_ARTIFACTS"] = mm6AllArtifacts ? "1" : "0"
            let fortunesTurn = mm6ChestReroll || mm6MonsterLootReroll
            environment["ENROTH_MM6_CHEST_REROLL"] = fortunesTurn ? "1" : "0"
            environment["ENROTH_MM6_MONSTER_LOOT_REROLL"] = fortunesTurn ? "1" : "0"
            environment.removeValue(forKey: "ENROTH_MM7_VENDOR_REFRESH_ON_ENTRY")
            environment.removeValue(forKey: "OPENENROTH_MM7_PATH")
        case .fork:
            environment["ENROTH_MM7_HORSESHOE_SKILL_POINTS"] = horseshoeSkillPoints ? "1" : "0"
            environment["ENROTH_MM7_VENDOR_REFRESH_ON_ENTRY"] = "0"
            environment["ENROTH_MM7_ALL_ARTIFACTS_STORAGE"] = "0"
            environment["ENROTH_MM7_CHEST_REROLL"] = "0"
            environment["ENROTH_MM7_MONSTER_LOOT_REROLL"] = "0"
            environment["ENROTH_MM7_DRAGOON_CLASS"] = "0"
            if let modRoot {
                environment["ENROTH_MM7_MOD_DIR"] = modRoot.path
                if vendorRefresh { environment["ENROTH_MM7_VENDOR_REFRESH_ON_ENTRY"] = "1" }
                if allArtifactsStorage { environment["ENROTH_MM7_ALL_ARTIFACTS_STORAGE"] = "1" }
                if chestReroll || monsterLootReroll { environment["ENROTH_MM7_CHEST_REROLL"] = "1" }
                if chestReroll || monsterLootReroll { environment["ENROTH_MM7_MONSTER_LOOT_REROLL"] = "1" }
                environment["ENROTH_MM7_MINOTAUR_CLERIC"] = minotaurCleric ? "1" : "0"
                if dragoonClass { environment["ENROTH_MM7_DRAGOON_CLASS"] = "1" }
            }
        case .upstream:
            environment.removeValue(forKey: "ENROTH_MM7_VENDOR_REFRESH_ON_ENTRY")
            environment.removeValue(forKey: "OPENENROTH_MM7_PATH") // Upstream's fallback MM7 data path.
        }
        return environment
    }
}
