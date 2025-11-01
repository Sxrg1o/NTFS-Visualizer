import traceback
from PyQt6.QtCore import QObject, QRunnable, pyqtSlot, pyqtSignal, QThreadPool
class WorkerSignals(QObject):
    finished = pyqtSignal(object, object)
    progress = pyqtSignal(int)

class GenericWorker(QRunnable):
    def __init__(self, fn, *args, **kwargs):
        super().__init__()
        self.setAutoDelete(False)
        self.fn = fn
        self.args = args
        self.kwargs = kwargs
        self.signals = WorkerSignals()

    @pyqtSlot()
    def run(self):
        result = None
        error = None
        try:
            result = self.fn(*self.args, **self.kwargs)
        except BaseException as e:
            exctype, value = type(e), e
            formatted_traceback = traceback.format_exc()
            error = (exctype, value, formatted_traceback)
            print(formatted_traceback)
        finally:
            self.signals.finished.emit(result, error)

class ThreadPoolManager(QObject):
    _instance = None

    @staticmethod
    def instance():
        if ThreadPoolManager._instance is None:
            ThreadPoolManager._instance = ThreadPoolManager()
        return ThreadPoolManager._instance

    def __init__(self):
        if ThreadPoolManager._instance is not None:
            raise Exception("Use ThreadPoolManager.instance()")

        super().__init__()
        self.threadpool = QThreadPool()

    def submit_task(self, fn, *args, **kwargs):
        worker = GenericWorker(fn, *args, **kwargs)
        self.threadpool.start(worker)
        return worker
