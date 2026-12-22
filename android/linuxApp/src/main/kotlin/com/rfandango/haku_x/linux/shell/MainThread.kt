package com.rfandango.haku_x.linux.shell

import kotlinx.coroutines.InternalCoroutinesApi
import kotlinx.coroutines.MainCoroutineDispatcher
import kotlinx.coroutines.internal.MainDispatcherFactory
import java.util.concurrent.ConcurrentLinkedQueue
import kotlin.coroutines.CoroutineContext

/**
 * Dispatchers.Main: the shell's thread, which has the window, Skia and the
 * Compose scene. What is dispatched waits in a queue for the shell's loop
 * ([drain]), and wakes it.
 */
internal object MainThread : MainCoroutineDispatcher() {
  private val queue = ConcurrentLinkedQueue<Runnable>()

  @Volatile private var thread: Thread? = null

  @Volatile private var wake: () -> Unit = {}

  /** This thread is the main one from now on; [wake] ends its wait. */
  fun become(wake: () -> Unit) {
    this.wake = wake
    thread = Thread.currentThread()
  }

  override fun dispatch(context: CoroutineContext, block: Runnable) {
    queue.add(block)
    if (Thread.currentThread() !== thread) wake()
  }

  /** Runs what is queued now; what that queues itself is left for the next round. */
  fun drain() {
    repeat(queue.size) { queue.poll()?.run() }
  }

  val idle: Boolean get() = queue.isEmpty()

  override val immediate: MainCoroutineDispatcher = object : MainCoroutineDispatcher() {
    override val immediate get() = this

    override fun isDispatchNeeded(context: CoroutineContext) = Thread.currentThread() !== thread

    override fun dispatch(context: CoroutineContext, block: Runnable) = MainThread.dispatch(context, block)
  }
}

/** By META-INF/services. Swing's is not in the class path (build.gradle.kts). */
@OptIn(InternalCoroutinesApi::class)
internal class MainThreadFactory : MainDispatcherFactory {
  override val loadPriority get() = Int.MAX_VALUE

  override fun createDispatcher(allFactories: List<MainDispatcherFactory>): MainCoroutineDispatcher = MainThread
}
