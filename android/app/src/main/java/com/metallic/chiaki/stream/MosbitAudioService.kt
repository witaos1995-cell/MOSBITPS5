// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
// Mosbit: mantiene el audio de la consola sonando con la pantalla apagada (servicio en primer plano)
package com.metallic.chiaki.stream

import android.app.Notification
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.PendingIntent
import android.app.Service
import android.content.Context
import android.content.Intent
import android.content.pm.ServiceInfo
import android.net.wifi.WifiManager
import android.os.Build
import android.os.IBinder
import android.os.PowerManager
import androidx.core.app.NotificationCompat
import androidx.core.content.ContextCompat
import com.metallic.chiaki.R

class MosbitAudioService : Service()
{
	companion object
	{
		private const val CANAL = "mosbit_audio"
		private const val ID = 7171
		fun iniciar(ctx: Context)
		{
			try { ContextCompat.startForegroundService(ctx, Intent(ctx, MosbitAudioService::class.java)) }
			catch(e: Exception) { /* Android no lo permitio: el audio sigue mientras la app este visible */ }
		}
		fun detener(ctx: Context) { ctx.stopService(Intent(ctx, MosbitAudioService::class.java)) }
	}

	private var wake: PowerManager.WakeLock? = null
	private var wifi: WifiManager.WifiLock? = null

	override fun onBind(intent: Intent?): IBinder? = null

	override fun onStartCommand(intent: Intent?, flags: Int, startId: Int): Int
	{
		val nm = getSystemService(NOTIFICATION_SERVICE) as NotificationManager
		if(Build.VERSION.SDK_INT >= Build.VERSION_CODES.O)
			nm.createNotificationChannel(NotificationChannel(CANAL, "Mosbit PS5", NotificationManager.IMPORTANCE_LOW))
		val abrir = PendingIntent.getActivity(this, 0,
			packageManager.getLaunchIntentForPackage(packageName)?.apply { addFlags(Intent.FLAG_ACTIVITY_NEW_TASK or Intent.FLAG_ACTIVITY_RESET_TASK_IF_NEEDED) } ?: Intent(),
			PendingIntent.FLAG_IMMUTABLE or PendingIntent.FLAG_UPDATE_CURRENT)
		val n: Notification = NotificationCompat.Builder(this, CANAL)
			.setSmallIcon(R.mipmap.ic_launcher)
			.setContentTitle("Mosbit PS5")
			.setContentText("Escuchando la consola con Mosbit")
			.setOngoing(true)
			.setContentIntent(abrir)
			.build()
		if(Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q)
			startForeground(ID, n, ServiceInfo.FOREGROUND_SERVICE_TYPE_MEDIA_PLAYBACK)
		else
			startForeground(ID, n)
		if(wake == null)
			wake = (getSystemService(POWER_SERVICE) as PowerManager).newWakeLock(PowerManager.PARTIAL_WAKE_LOCK, "mosbit:audio").apply { setReferenceCounted(false); acquire(6 * 60 * 60 * 1000L) }
		if(wifi == null)
		{
			val modo = if(Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q) WifiManager.WIFI_MODE_FULL_LOW_LATENCY else @Suppress("DEPRECATION") WifiManager.WIFI_MODE_FULL_HIGH_PERF
			wifi = (applicationContext.getSystemService(WIFI_SERVICE) as WifiManager).createWifiLock(modo, "mosbit:wifi").apply { setReferenceCounted(false); acquire() }
		}
		return START_NOT_STICKY
	}

	override fun onDestroy()
	{
		wake?.let { if(it.isHeld) it.release() }; wake = null
		wifi?.let { if(it.isHeld) it.release() }; wifi = null
		super.onDestroy()
	}
}
