package com.rfandango.haku_x.platform

import com.rfandango.haku_x.res.Texts
import java.io.File
import java.io.InputStream
import java.net.Inet4Address
import java.net.InterfaceAddress
import java.net.NetworkInterface
import java.util.Locale
import java.util.TimeZone

/**
 * The shared app's platform on Linux.
 *
 * home: HAKUX_HOME (files/, shared_prefs/, cache/: docs/linux/design/01-run-contract.md).
 * assetsDir: the folder the repository's mods/ is packed in, as Android's assets are.
 * env: the environment (HAKUX_GAMES), another in a test; inputDir and deviceDir: the controllers', likewise.
 */
class LinuxPlatform(
  home: File,
  private val assetsDir: File,
  version: String,
  debug: Boolean = false,
  env: Map<String, String> = System.getenv(),
  inputDir: File = File("/sys/class/input"),
  deviceDir: File = File("/dev/input"),
) : AppPlatform {
  override val filesDir = File(home, "files").apply { mkdirs() }
  override val cacheDir = File(home, "cache").apply { mkdirs() }
  override val externalDir: File? = null

  /** The contract's files with the game program. */
  val runDir: File get() = File(cacheDir, "run")

  private val prefsDir = File(home, "shared_prefs")
  private val stores = HashMap<String, KeyValueStore>()

  override fun prefs(name: String): KeyValueStore =
    synchronized(stores) { stores.getOrPut(name) { FileKeyValueStore(prefsDir, name) } }

  override val mainProcess = true

  override val build by lazy { BuildInfo(version, debug, "$version-${assetsStamp()}", "Linux") }

  /** The packed files' sizes and times: other ones, and what was unpacked of them is old. */
  private fun assetsStamp(): String {
    val files = assetsDir.walkTopDown().filter { it.isFile }.sortedBy { it.path }
    return "%08x".format(files.map { Triple(it.relativeTo(assetsDir).path, it.length(), it.lastModified()) }.toList().hashCode())
  }

  override val assets = object : BundledAssets {
    override fun list(path: String): List<String> = File(assetsDir, path).list().orEmpty().sorted()
    override fun open(path: String): InputStream = File(assetsDir, path).inputStream()
  }

  override val storage: GamesStorage = FileStorage()

  /** HAKUX_GAMES: absolute paths between colons (Thimsy OS gives the drives' ROMs/xbox). Read as asked: a drive may come later. */
  private val gamesPaths = env["HAKUX_GAMES"].orEmpty().split(':').filter { it.startsWith("/") }

  override val providedGamesFolders: List<String>
    get() = gamesPaths.filter { File(it).isDirectory }.distinct()

  override val device = object : DeviceInfo {
    override val language: String get() = Locale.getDefault().language
    override val timeZoneOffset get() = TimeZone.getDefault().getOffset(System.currentTimeMillis()) / 60_000
    override fun broadcastAddress(): String? = localIpv4()?.let { (address, bits) -> broadcastOf(address, bits) }
  }

  /** The first network interface that's up with an IPv4 address: no loopback, no tunnel (a VPN's). */
  private fun localIpv4(): Pair<ByteArray, Int>? = runCatching {
    NetworkInterface.getNetworkInterfaces().asSequence()
      .filter { it.isUp && !it.isLoopback && !it.isPointToPoint && !it.isVirtual && it.hardwareAddress != null }
      .filter { n -> VIRTUAL.none { n.name.startsWith(it) } }
      .sortedBy { it.index }
      .flatMap { it.interfaceAddresses.asSequence() }
      .firstOrNull { a: InterfaceAddress -> a.address is Inet4Address }
      ?.let { it.address.address to it.networkPrefixLength.toInt() }
  }.getOrNull()

  internal val linuxPads = LinuxPads(inputDir, deviceDir)
  override val pads: PadDevices get() = linuxPads

  override fun getString(id: Int, vararg args: Any): String = Texts.strings[id].fill(args)

  override fun getQuantityString(id: Int, count: Int, vararg args: Any): String =
    Texts.plurals[id].let { (one, other) -> if (count == 1) one else other }.fill(args)

  private fun String.fill(args: Array<out Any>) = if (args.isEmpty()) this else format(*args)

  override val formats: Formats = LinuxFormats

  override val updater = null
  override val logs = null

  companion object {
    /** Bridges and tunnels that other software makes. */
    private val VIRTUAL = listOf("docker", "br-", "veth", "virbr", "tun", "tap", "wg", "tailscale", "zt")

    /** The home folder by the contract's rule. */
    fun home(env: Map<String, String> = System.getenv()): File {
      fun dir(name: String) = env[name]?.takeIf { it.isNotEmpty() }
      dir("HAKUX_HOME")?.let { return File(it).absoluteFile }
      val data = dir("XDG_DATA_HOME") ?: "${dir("HOME") ?: System.getProperty("user.home")}/.local/share"
      return File(data, "hakux").absoluteFile
    }
  }
}
