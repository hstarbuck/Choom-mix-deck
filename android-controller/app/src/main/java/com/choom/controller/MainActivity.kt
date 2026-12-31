package com.choom.controller

import android.app.Activity
import android.graphics.Canvas
import android.graphics.Paint
import android.graphics.Color
import android.os.Bundle
import android.view.Gravity
import android.view.MotionEvent
import android.view.View
import android.view.WindowManager
import android.os.Build
import android.widget.Button
import android.widget.EditText
import android.widget.LinearLayout
import android.widget.SeekBar
import android.widget.TextView
import org.json.JSONObject
import java.io.BufferedReader
import java.io.InputStreamReader
import java.io.PrintWriter
import java.net.InetSocketAddress
import java.net.Socket
import java.io.IOException
import java.util.concurrent.ArrayBlockingQueue
import java.util.concurrent.Executors
import java.util.concurrent.RejectedExecutionException
import java.util.concurrent.ThreadPoolExecutor
import java.util.concurrent.TimeUnit
import kotlin.math.PI
import kotlin.math.atan2

private const val PORT = 43821
private val bg = Color.rgb(18, 20, 24)
private val panel = Color.rgb(31, 35, 42)
private val accentA = Color.rgb(60, 178, 220)
private val accentB = Color.rgb(231, 153, 69)

class MainActivity : Activity() {
    private val io = Executors.newSingleThreadExecutor()
    // Socket writes must never run on Android's UI thread (jog input can be high-rate).
    private val writerIo = ThreadPoolExecutor(
        1, 1, 0L, TimeUnit.MILLISECONDS, ArrayBlockingQueue<Runnable>(256),
        { task -> Thread(task, "CHOOM controller writer").apply { isDaemon = true } },
        ThreadPoolExecutor.AbortPolicy()
    )
    @Volatile private var connectionGeneration = 0
    @Volatile private var socket: Socket? = null
    @Volatile private var writer: PrintWriter? = null
    private lateinit var status: TextView
    private lateinit var connectionBar: LinearLayout
    private lateinit var host: EditText
    private lateinit var pin: EditText
    private val controls = mutableMapOf<String, SeekBar>()
    private val deckStatus = mutableMapOf<Int, TextView>()

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        window.statusBarColor = bg
        window.navigationBarColor = bg
        window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.P) {
            window.attributes = window.attributes.apply {
                layoutInDisplayCutoutMode = WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES
            }
        }
        hideSystemChrome()
        buildUi()
    }

    /**
     * Keep the controller edge-to-edge in landscape. Android 15/16 can enforce
     * edge-to-edge for targetSdk 35 and may restore system bars after focus changes,
     * so use WindowInsetsController on modern Android and re-apply immersive mode
     * whenever the activity regains focus.
     */
    @Suppress("DEPRECATION")
    private fun hideSystemChrome() {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            window.setDecorFitsSystemWindows(false)
            window.insetsController?.let { controller ->
                controller.hide(android.view.WindowInsets.Type.statusBars() or
                    android.view.WindowInsets.Type.navigationBars())
                controller.systemBarsBehavior =
                    android.view.WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE
            }
        } else {
            window.decorView.systemUiVisibility =
                View.SYSTEM_UI_FLAG_FULLSCREEN or
                View.SYSTEM_UI_FLAG_HIDE_NAVIGATION or
                View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY or
                View.SYSTEM_UI_FLAG_LAYOUT_STABLE or
                View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN or
                View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION
        }
    }

    override fun onWindowFocusChanged(hasFocus: Boolean) {
        super.onWindowFocusChanged(hasFocus)
        if (hasFocus) hideSystemChrome()
    }

    private fun dp(value: Int): Int = (value * resources.displayMetrics.density + 0.5f).toInt()

    private fun buildUi() {
        // Reserve the connection controls before measuring the flexible deck area.
        // Fixed heights are in dp so the row remains usable across phone densities.
        val root = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setBackgroundColor(bg)
            setPadding(dp(4), dp(4), dp(4), dp(4))
        }
        connectionBar = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
            minimumHeight = dp(48)
        }
        host = EditText(this).apply { hint = "Laptop IP address"; setSingleLine(); setTextColor(Color.WHITE); setHintTextColor(0xff9299a5.toInt()); textSize = 14f; setBackgroundColor(panel); setPadding(dp(10), dp(4), dp(10), dp(4)); setText("") }
        pin = EditText(this).apply { hint = "6-digit PIN"; setSingleLine(); inputType = android.text.InputType.TYPE_CLASS_NUMBER; filters = arrayOf(android.text.InputFilter.LengthFilter(6)); setTextColor(Color.WHITE); setHintTextColor(0xff9299a5.toInt()); textSize = 14f; setBackgroundColor(panel); setPadding(dp(10), dp(4), dp(10), dp(4)); setEms(7) }
        val connectButton = Button(this).apply { text = "CONNECT"; setOnClickListener { connect(host.text.toString().trim(), pin.text.toString().trim()) } }
        status = TextView(this).apply { text = "Connect to CHOOM on your laptop's Wi-Fi network"; setTextColor(0xffaeb6c2.toInt()); textSize = 12f; gravity = Gravity.CENTER_VERTICAL }
        connectionBar.addView(host, LinearLayout.LayoutParams(0, dp(40), 1.45f))
        connectionBar.addView(pin, LinearLayout.LayoutParams(0, dp(40), 1f).apply { setMargins(dp(4), 0, dp(4), 0) })
        connectionBar.addView(connectButton, LinearLayout.LayoutParams(dp(88), dp(40)))
        root.addView(connectionBar, LinearLayout.LayoutParams(-1, dp(48)))
        root.addView(status, LinearLayout.LayoutParams(-1, dp(20)))

        val decks = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL; gravity = Gravity.CENTER; weightSum = 2.82f }
        decks.addView(deckPanel(0), LinearLayout.LayoutParams(0, -1, 1f))
        decks.addView(mixerPanel(), LinearLayout.LayoutParams(0, -1, 0.82f))
        decks.addView(deckPanel(1), LinearLayout.LayoutParams(0, -1, 1f))
        root.addView(decks, LinearLayout.LayoutParams(-1, 0, 1f))
        setContentView(root)
    }

    private fun deckPanel(deck: Int): View {
        val id = deck + 1
        val colour = if (deck == 0) accentA else accentB
        val box = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL; setBackgroundColor(panel); setPadding(dp(5), dp(4), dp(5), dp(4)) }
        val heading = TextView(this).apply { text = "DECK ${if (deck == 0) "A" else "B"}"; textSize = 17f; setTextColor(colour); gravity = Gravity.CENTER }
        val detail = TextView(this).apply { text = "EMPTY  ·  -- BPM"; textSize = 11f; setTextColor(0xffaeb6c2.toInt()); gravity = Gravity.CENTER }
        deckStatus[deck] = detail
        box.addView(heading)
        box.addView(detail)
        box.addView(JogWheelView(this) { ticks -> send("deck$id.jog.wheel", ticks) }.apply {
            onTouchChange = { down -> send("deck$id.jog.touch", if (down) 1f else 0f) }
        }, LinearLayout.LayoutParams(-1, 0, 1f).apply { height = 0; setMargins(dp(4), dp(2), dp(4), dp(2)) })

        val transport = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL; gravity = Gravity.CENTER }
        transport.addView(Button(this).apply { text = "PLAY"; setOnClickListener { send("deck$id.play", 1f) } }, LinearLayout.LayoutParams(0, dp(44), 1f))
        val cue = Button(this).apply { text = "CUE" }
        cue.setOnTouchListener { _, event ->
            when (event.action) {
                MotionEvent.ACTION_DOWN -> send("deck$id.cue", 1f)
                MotionEvent.ACTION_UP, MotionEvent.ACTION_CANCEL -> send("deck$id.cue", 0f)
            }; true
        }
        transport.addView(cue, LinearLayout.LayoutParams(0, dp(44), 1f))
        box.addView(transport)
        addSlider(box, "TRIM", "deck$id.trim", 0.5f)
        addSlider(box, "HIGH", "deck$id.eqHigh", 0.5f)
        addSlider(box, "MID", "deck$id.eqMid", 0.5f)
        addSlider(box, "LOW", "deck$id.eqLow", 0.5f)
        addSlider(box, "CHANNEL", "deck$id.fader", 1f)
        return box
    }

    private fun mixerPanel(): View {
        val box = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL; gravity = Gravity.CENTER; setBackgroundColor(Color.rgb(24, 27, 33)); setPadding(dp(8), dp(8), dp(8), dp(8)) }
        box.addView(TextView(this).apply { text = "MIXER"; textSize = 16f; setTextColor(Color.WHITE); gravity = Gravity.CENTER })
        addSlider(box, "MASTER", "master.gain", 0.9f)
        addSlider(box, "HEADPHONES", "hp.vol", 0.9f)
        addSlider(box, "CUE / MASTER", "hp.mix", 0.5f)
        val spacer = View(this)
        box.addView(spacer, LinearLayout.LayoutParams(dp(1), 0, 1f))
        addSlider(box, "CROSSFADER", "xf.pos", 0f)
        val reset = Button(this).apply { text = "CENTRE"; setOnClickListener { send("param:xf.pos", 0.5f) } }
        box.addView(reset, LinearLayout.LayoutParams(-1, dp(42)))
        return box
    }

    private fun addSlider(parent: LinearLayout, label: String, action: String, initial: Float) {
        val wrap = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL; gravity = Gravity.CENTER_VERTICAL; setPadding(dp(2), 0, dp(2), 0) }
        val caption = TextView(this).apply { text = label; textSize = 9f; setTextColor(0xffb8c0cb.toInt()) }
        val bar = SeekBar(this).apply {
            max = 1000
            progress = (initial * max).toInt()
            setOnSeekBarChangeListener(object : SeekBar.OnSeekBarChangeListener {
                override fun onProgressChanged(seekBar: SeekBar?, progress: Int, fromUser: Boolean) { if (fromUser) send("param:$action", progress / 1000f) }
                override fun onStartTrackingTouch(seekBar: SeekBar?) {}
                override fun onStopTrackingTouch(seekBar: SeekBar?) {}
            })
        }
        controls[action] = bar
        wrap.addView(caption, LinearLayout.LayoutParams(dp(66), -1))
        wrap.addView(bar, LinearLayout.LayoutParams(0, dp(30), 1f))
        parent.addView(wrap, LinearLayout.LayoutParams(-1, dp(36)))
    }

    private fun connect(address: String, code: String) {
        if (address.isBlank() || code.length != 6) { status.text = "Enter laptop IP and the PIN shown in CHOOM"; return }
        val generation = ++connectionGeneration
        status.text = "Connecting to laptop…"
        socket?.close()
        writer = null
        io.execute {
            try {
                val s = Socket()
                socket = s // publish before connect so a newer attempt can cancel this one
                if (generation != connectionGeneration) { s.close(); return@execute }
                s.tcpNoDelay = true
                s.connect(InetSocketAddress(address, PORT), 4000)
                s.soTimeout = 8000
                socket = s
                val out = PrintWriter(s.getOutputStream(), true)
                writer = out
                val reader = BufferedReader(InputStreamReader(s.getInputStream(), Charsets.UTF_8))
                var helloSent = false
                while (!s.isClosed) {
                    val line = reader.readLine() ?: break
                    val message = JSONObject(line)
                    when (message.optString("type")) {
                        "pair_required" -> {
                            if (!helloSent) {
                                synchronized(out) {
                                    out.println(JSONObject().put("type", "hello").put("protocol", 1).put("pin", code))
                                    if (out.checkError()) throw IOException("Could not send pairing response")
                                }
                                helloSent = true
                                runOnUiThread { if (generation == connectionGeneration) status.text = "Laptop reached · sending PIN…" }
                            }
                        }
                        "paired" -> {
                            s.soTimeout = 0
                            runOnUiThread { if (generation == connectionGeneration) { status.text = "CONNECTED  ·  CHOOM is the audio engine"; connectionBar.visibility = View.GONE } }
                        }
                        "pair_error" -> { runOnUiThread { if (generation == connectionGeneration) status.text = "Incorrect PIN · check the current CHOOM PIN" }; s.close(); break }
                        "state" -> applyState(message)
                    }
                }
            } catch (e: Exception) {
                val reason = when {
                    e is java.net.SocketTimeoutException -> "Laptop replied, but PIN pairing timed out"
                    e is java.net.ConnectException -> "Laptop unreachable · check IP and Windows firewall"
                    else -> e.message ?: "connection unavailable"
                }
                runOnUiThread { if (generation == connectionGeneration) status.text = "Connection failed  ·  $reason" }
            } finally {
                if (generation == connectionGeneration) {
                    socket = null
                    writer = null
                    runOnUiThread {
                        if (generation == connectionGeneration) {
                            if (status.text.startsWith("CONNECTED")) status.text = "Disconnected  ·  playback continues on laptop"
                            connectionBar.visibility = View.VISIBLE
                        }
                    }
                }
            }
        }
    }

    private fun send(action: String, value: Float) {
        val out = writer ?: return
        val activeSocket = socket ?: return
        val line = JSONObject().put("type", "control").put("action", action).put("value", value.toDouble())
        try {
            writerIo.execute {
                synchronized(out) {
                    out.println(line)
                    if (out.checkError()) activeSocket.close()
                }
            }
        } catch (_: RejectedExecutionException) {
            // A saturated writer queue means controls are no longer being delivered in time.
            activeSocket.close()
        }
    }

    private fun applyState(message: JSONObject) {
        val params = message.optJSONObject("params") ?: return
        runOnUiThread {
            for ((id, bar) in controls) {
                if (!bar.isPressed && params.has(id)) bar.progress = (params.optDouble(id, 0.0) * 1000).toInt().coerceIn(0, 1000)
            }
            val decks = message.optJSONArray("decks") ?: return@runOnUiThread
            for (d in 0..1) {
                val state = decks.optJSONObject(d) ?: continue
                val loaded = state.optBoolean("loaded")
                val playing = state.optBoolean("playing")
                val bpm = state.optDouble("bpm", 0.0)
                val seconds = state.optDouble("position") / state.optDouble("sampleRate", 44100.0)
                deckStatus[d]?.text = (if (!loaded) "EMPTY" else if (playing) "PLAYING" else "PAUSED") +
                    "  ·  ${"%.1f".format(bpm)} BPM  ·  ${"%02d:%02d".format((seconds / 60).toInt(), seconds.toInt() % 60)}"
            }
        }
    }

    override fun onDestroy() {
        connectionGeneration++
        socket?.close()
        io.shutdownNow()
        writerIo.shutdownNow()
        super.onDestroy()
    }
}

private class JogWheelView(context: android.content.Context, val onDelta: (Float) -> Unit) : View(context) {
    private val density = context.resources.displayMetrics.density
    private val fill = Paint(Paint.ANTI_ALIAS_FLAG).apply { color = Color.rgb(12, 14, 18) }
    private val rim = Paint(Paint.ANTI_ALIAS_FLAG).apply { color = 0xff657181.toInt(); style = Paint.Style.STROKE; strokeWidth = 5f * density }
    private val label = Paint(Paint.ANTI_ALIAS_FLAG).apply { color = Color.WHITE; textAlign = Paint.Align.CENTER; textSize = 30f * density }
    var onTouchChange: ((Boolean) -> Unit)? = null
    private var lastAngle = 0.0
    private var touching = false

    override fun onDraw(canvas: Canvas) {
        super.onDraw(canvas)
        val r = minOf(width, height) * 0.43f
        val cx = width / 2f; val cy = height / 2f
        canvas.drawCircle(cx, cy, r, fill)
        canvas.drawCircle(cx, cy, r, rim)
        canvas.drawCircle(cx, cy, r * 0.72f, rim)
        canvas.drawCircle(cx, cy, r * 0.18f, rim)
        canvas.drawText("JOG", cx, cy + label.textSize / 3f, label)
    }

    override fun onTouchEvent(event: MotionEvent): Boolean {
        val x = event.x - width / 2f
        val y = event.y - height / 2f
        val angle = atan2(y.toDouble(), x.toDouble())
        when (event.action) {
            MotionEvent.ACTION_DOWN -> {
                touching = true; lastAngle = angle; onTouchChange?.invoke(true); parent.requestDisallowInterceptTouchEvent(true); return true
            }
            MotionEvent.ACTION_MOVE -> {
                var delta = angle - lastAngle
                while (delta > PI) delta -= 2 * PI
                while (delta < -PI) delta += 2 * PI
                lastAngle = angle
                val ticks = (delta * 1200.0 / (2 * PI)).toFloat()
                if (ticks != 0f) onDelta(ticks)
                return true
            }
            MotionEvent.ACTION_UP, MotionEvent.ACTION_CANCEL -> {
                if (touching) onTouchChange?.invoke(false)
                touching = false; performClick(); return true
            }
        }
        return true
    }

    override fun performClick(): Boolean { super.performClick(); return true }
}
