import traceback
from PyQt6.QtCore import QObject, QRunnable, pyqtSlot, pyqtSignal, QThreadPool

class WorkerSignals(QObject):
    """
    Define las señales disponibles desde un hilo de trabajo genérico.

    Señales:
        finished: No lleva datos, solo indica que la tarea terminó.
        error: Emite una tupla (tipo_excepcion, excepcion, traceback_str).
        result: Emite el objeto resultado de la función ejecutada.
        progress: Emite un int para reportar el progreso.
    """
    finished = pyqtSignal()
    error = pyqtSignal(tuple)
    result = pyqtSignal(object)
    progress = pyqtSignal(int)

class GenericWorker(QRunnable):
    def __init__(self, fn, *args, **kwargs):
        super().__init__()
        self.fn = fn
        self.args = args
        self.kwargs = kwargs
        self.signals = WorkerSignals()

        self.kwargs['progress_callback'] = self.signals.progress

    @pyqtSlot()
    def run(self):
        try:
            result = self.fn(*self.args, **self.kwargs)
        except Exception as e:
            exctype, value = type(e), e
            formatted_traceback = traceback.format_exc()
            self.signals.error.emit((exctype, value, formatted_traceback))
        else:
            self.signals.result.emit(result)
        finally:
            self.signals.finished.emit()

class ThreadPoolManager(QObject):
    _instance = None

    @staticmethod
    def instance():
        if ThreadPoolManager._instance is None:
            ThreadPoolManager._instance = ThreadPoolManager()
        return ThreadPoolManager._instance

    def __init__(self):
        if ThreadPoolManager._instance is not None:
            raise Exception("Usa ThreadPoolManager.instance()")

        super().__init__()
        self.threadpool = QThreadPool()
        print(f"✅ Gestor de hilos iniciado. Máximo de hilos: {self.threadpool.maxThreadCount()}")

    def submit_task(self, fn, *args, **kwargs):
        """
        Envía una tarea para ser ejecutada en el pool de hilos.

        Args:
            fn: La función que se ejecutará.
            *args: Argumentos posicionales para la función.
            **kwargs: Argumentos de palabra clave para la función.

        Returns:
            El worker creado.
        """
        worker = GenericWorker(fn, *args, **kwargs)
        self.threadpool.start(worker)
        return worker
