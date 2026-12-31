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
import android.widget.Button
import android.widget.EditText
import android.widget.LinearLayout
import android.widget.SeekBar
import android.widget.TextView
import org.json.JSONObject
import java.io.BufferedInputStream
import java.io.PrintWriter
import java.io.OutputStreamWriter
import java.nio.charset.StandardCharsets
import java.net.InetSocketAddress
import java.net.Socket
import java.io.IOException
import java.util.concurrent.ArrayBlockingQueue
import java.util.concurrent.Executors
import java.util.concurrent.RejectedExecutionException
import java.util.concurrent.ThreadPoolExecutor
import java.util.concurrent.TimeUnit
import java.util.Locale
import kotlin.math.PI
import kotlin.math.atan2
import kotlin.math.cos
import kotlin.math.sin

private const val PORT = 43821
private val bg = Color.rgb(5, 5, 5)
private val panel = Color.rgb(20, 20, 20)
private val panelRaised = Color.rgb(29, 29, 29)
private val accentA = Color.WHITE
private val accentB = Color.rgb(166, 166, 166)
private val accentRed = Color.rgb(235, 35, 45)
private val mutedText = Color.rgb(150, 150, 150)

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
    private lateinit var deckRow: LinearLayout
    private lateinit var mixerToggle: Button
    private var mixerExpanded = true
    private val controls = mutableMapOf<String, SeekBar>()
    private val controlValues = mutableMapOf<String, TextView>()
    private val deckStatus = mutableMapOf<Int, TextView>()

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        window.statusBarColor = bg
        window.navigationBarColor = bg
        window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
        buildUi()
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

        deckRow = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL; gravity = Gravity.CENTER }
        deckRow.addView(deckPanel(0), LinearLayout.LayoutParams(0, -1, 1f))
        deckRow.addView(mixerPanel(), LinearLayout.LayoutParams(0, -1, 0.82f))
        deckRow.addView(deckPanel(1), LinearLayout.LayoutParams(0, -1, 1f))
        root.addView(deckRow, LinearLayout.LayoutParams(-1, 0, 1f))
        setContentView(root)
        applyMixerLayout()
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
        transport.addView(Button(this).apply {
            text = "PLAY"
            textSize = 11f
            setTextColor(Color.WHITE)
            backgroundTintList = android.content.res.ColorStateList.valueOf(accentRed)
            setOnClickListener { send("deck$id.play", 1f) }
        }, LinearLayout.LayoutParams(0, dp(44), 1f).apply { rightMargin = dp(3) })
        val cue = Button(this).apply {
            text = "CUE"
            textSize = 11f
            setTextColor(Color.WHITE)
            backgroundTintList = android.content.res.ColorStateList.valueOf(Color.rgb(55, 55, 55))
        }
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
        val box = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            gravity = Gravity.CENTER
            setBackgroundColor(panelRaised)
            setPadding(dp(6), dp(8), dp(6), dp(8))
        }
        val heading = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
        }
        heading.addView(TextView(this).apply {
            text = "PERFORMANCE MIXER"
            textSize = 13f
            letterSpacing = 0.16f
            setTextColor(Color.WHITE)
            gravity = Gravity.CENTER_VERTICAL
        }, LinearLayout.LayoutParams(0, dp(38), 1f))
        mixerToggle = Button(this).apply {
            text = "EXPAND +"
            textSize = 9f
            isAllCaps = false
            minWidth = 0
            minimumWidth = 0
            setTextColor(Color.WHITE)
            backgroundTintList = android.content.res.ColorStateList.valueOf(Color.rgb(48, 48, 48))
            setPadding(dp(4), 0, dp(4), 0)
            setOnClickListener {
                mixerExpanded = !mixerExpanded
                applyMixerLayout()
            }
        }
        heading.addView(mixerToggle, LinearLayout.LayoutParams(-2, dp(36)))
        box.addView(heading)
        val rule = View(this).apply { setBackgroundColor(Color.rgb(65, 65, 65)) }
        box.addView(rule, LinearLayout.LayoutParams(-1, dp(1)).apply { bottomMargin = dp(8) })
        addSectionLabel(box, "OUTPUT CONTROL")
        addSlider(box, "MASTER", "master.gain", 0.9f)
        addSlider(box, "HEADPHONES", "hp.vol", 0.9f)
        addSlider(box, "CUE / MASTER", "hp.mix", 0.5f)
        val spacer = View(this)
        box.addView(spacer, LinearLayout.LayoutParams(dp(1), 0, 1f))
        addSectionLabel(box, "BLEND")
        addSlider(box, "CROSSFADER", "xf.pos", 0.5f)
        val reset = Button(this).apply {
            text = "CENTRE CROSSFADER"
            textSize = 10f
            isAllCaps = false
            setTextColor(Color.WHITE)
            backgroundTintList = android.content.res.ColorStateList.valueOf(Color.rgb(48, 48, 48))
            setOnClickListener { send("param:xf.pos", 0.5f) }
        }
        box.addView(reset, LinearLayout.LayoutParams(-1, dp(40)))
        return box
    }

    private fun applyMixerLayout() {
        val deckWeight = if (mixerExpanded) 0.72f else 1f
        val mixerWeight = if (mixerExpanded) 1.56f else 0.82f
        for (index in 0..2) {
            val child = deckRow.getChildAt(index)
            val weight = if (index == 1) mixerWeight else deckWeight
            child.layoutParams = LinearLayout.LayoutParams(0, -1, weight)
        }
        mixerToggle.text = if (mixerExpanded) "COMPACT −" else "EXPAND +"
        deckRow.requestLayout()
    }

    private fun addSectionLabel(parent: LinearLayout, label: String) {
        parent.addView(TextView(this).apply {
            text = label
            textSize = 9f
            letterSpacing = 0.18f
            setTextColor(accentRed)
            gravity = Gravity.CENTER_VERTICAL
            setPadding(dp(2), dp(3), 0, 0)
        }, LinearLayout.LayoutParams(-1, dp(26)))
    }

    private fun addSlider(parent: LinearLayout, label: String, action: String, initial: Float) {
        val wrap = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL; gravity = Gravity.CENTER_VERTICAL; setPadding(dp(2), 0, dp(2), 0) }
        val caption = TextView(this).apply { text = label; textSize = 9f; setTextColor(mutedText) }
        val valueText = TextView(this).apply {
            text = String.format(Locale.ROOT, "%.2f", initial)
            textSize = 9f
            setTextColor(Color.WHITE)
            gravity = Gravity.CENTER
        }
        val bar = SeekBar(this).apply {
            max = 1000
            progress = (initial * max).toInt()
            progressTintList = android.content.res.ColorStateList.valueOf(Color.WHITE)
            thumbTintList = android.content.res.ColorStateList.valueOf(accentRed)
            progressBackgroundTintList = android.content.res.ColorStateList.valueOf(Color.rgb(75, 75, 75))
            setOnSeekBarChangeListener(object : SeekBar.OnSeekBarChangeListener {
                override fun onProgressChanged(seekBar: SeekBar?, progress: Int, fromUser: Boolean) {
                    valueText.text = String.format(Locale.ROOT, "%.2f", progress / 1000f)
                    if (fromUser) send("param:$action", progress / 1000f)
                }
                override fun onStartTrackingTouch(seekBar: SeekBar?) {}
                override fun onStopTrackingTouch(seekBar: SeekBar?) {}
            })
        }
        controls[action] = bar
        controlValues[action] = valueText
        wrap.addView(caption, LinearLayout.LayoutParams(dp(66), -1))
        wrap.addView(bar, LinearLayout.LayoutParams(0, dp(34), 1f))
        wrap.addView(valueText, LinearLayout.LayoutParams(dp(38), -1))
        parent.addView(wrap, LinearLayout.LayoutParams(-1, dp(40)))
    }

    private fun connect(address: String, code: String) {
        if (address.isBlank() || code.length != 6) { status.text = "Enter laptop IP and the PIN shown in CHOOM"; return }
        val generation = ++connectionGeneration
        status.text = "Connecting to laptop…"
        socket?.close()
        writer = null
        io.execute {
            var connection: Socket? = null
            try {
                val s = Socket()
                connection = s
                socket = s // publish before connect so a newer attempt can cancel this one
                if (generation != connectionGeneration) { s.close(); return@execute }
                s.tcpNoDelay = true
                s.connect(InetSocketAddress(address, PORT), 4000)
                s.soTimeout = 8000
                socket = s
                val out = PrintWriter(OutputStreamWriter(s.getOutputStream(), StandardCharsets.UTF_8))
                writer = out
                val reader = BufferedInputStream(s.getInputStream())
                var helloSent = false
                while (!s.isClosed) {
                    val line = readProtocolFrame(reader) ?: break
                    val message = try {
                        JSONObject(line)
                    } catch (e: org.json.JSONException) {
                        // A newline-terminated frame must be complete JSON. Report a useful
                        // protocol error instead of exposing the parser's low-level message.
                        throw IOException(describeInvalidProtocolFrame(line), e)
                    }
                    when (message.optString("type")) {
                        "pair_required" -> {
                            if (!helloSent) {
                                synchronized(out) {
                                    out.print(JSONObject().put("type", "hello").put("protocol", 1).put("pin", code).toString())
                                    out.print('\n')
                                    out.flush()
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
                // Always release this attempt's socket, including malformed-frame and parse failures.
                // Otherwise the desktop server remains blocked servicing a dead phone session.
                try { connection?.close() } catch (_: Exception) {}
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
                    out.print(line.toString())
                    out.print('\n')
                    out.flush()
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
                if (!bar.isPressed && params.has(id)) {
                    val progress = (params.optDouble(id, 0.0) * 1000).toInt().coerceIn(0, 1000)
                    bar.progress = progress
                    controlValues[id]?.text = String.format(Locale.ROOT, "%.2f", progress / 1000f)
                }
            }
            val decks = message.optJSONArray("decks") ?: return@runOnUiThread
            for (d in 0..1) {
                val state = decks.optJSONObject(d) ?: continue
                val loaded = state.optBoolean("loaded")
                val playing = state.optBoolean("playing")
                val bpm = state.optDouble("bpm", 0.0)
                val seconds = state.optDouble("position") / state.optDouble("sampleRate", 44100.0)
                deckStatus[d]?.apply {
                    text = (if (!loaded) "EMPTY" else if (playing) "PLAYING" else "PAUSED") +
                        "  ·  ${"%.1f".format(bpm)} BPM  ·  ${"%02d:%02d".format((seconds / 60).toInt(), seconds.toInt() % 60)}"
                    setTextColor(if (playing) accentRed else mutedText)
                }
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
    private val rim = Paint(Paint.ANTI_ALIAS_FLAG).apply { color = 0xff777777.toInt(); style = Paint.Style.STROKE; strokeWidth = 2f * density }
    private val ticks = Paint(Paint.ANTI_ALIAS_FLAG).apply { color = 0xff777777.toInt(); strokeWidth = 1.2f * density }
    private val marker = Paint(Paint.ANTI_ALIAS_FLAG).apply { color = accentRed; strokeWidth = 3f * density; strokeCap = Paint.Cap.ROUND }
    private val hub = Paint(Paint.ANTI_ALIAS_FLAG).apply { color = Color.rgb(34, 34, 34) }
    private val label = Paint(Paint.ANTI_ALIAS_FLAG).apply { color = Color.WHITE; textAlign = Paint.Align.CENTER; textSize = 24f * density; typeface = android.graphics.Typeface.create("sans-serif-medium", android.graphics.Typeface.NORMAL) }
    var onTouchChange: ((Boolean) -> Unit)? = null
    private var lastAngle = 0.0
    private var touching = false

    override fun onDraw(canvas: Canvas) {
        super.onDraw(canvas)
        val r = minOf(width, height) * 0.43f
        val cx = width / 2f; val cy = height / 2f
        canvas.drawCircle(cx, cy, r, fill)
        canvas.drawCircle(cx, cy, r, rim)
        for (i in 0 until 60) {
            val angle = -PI / 2.0 + i * (2.0 * PI / 60.0)
            val outer = r * 0.91f
            val inner = r * if (i % 5 == 0) 0.80f else 0.86f
            val x1 = cx + cos(angle).toFloat() * inner
            val y1 = cy + sin(angle).toFloat() * inner
            val x2 = cx + cos(angle).toFloat() * outer
            val y2 = cy + sin(angle).toFloat() * outer
            canvas.drawLine(x1, y1, x2, y2, ticks)
        }
        canvas.drawLine(cx, cy - r * 0.98f, cx, cy - r * 0.83f, marker)
        canvas.drawCircle(cx, cy, r * 0.69f, hub)
        canvas.drawCircle(cx, cy, r * 0.69f, rim)
        canvas.drawCircle(cx, cy, r * 0.18f, rim)
        canvas.drawText("CHOOM", cx, cy + label.textSize / 3f, label)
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
