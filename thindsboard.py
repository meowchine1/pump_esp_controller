from flask import Flask, jsonify
from flask_cors import CORS
import threading
import time
import random

app = Flask(__name__)
CORS(app)  # Разрешить CORS для всех источников, можно настроить конкретные источники

# Глобальный список с данными
data = []
device_ids = ['dev1', 'dev2', 'dev3']  # пример устройства

def generate_data():
    global data
    while True:
        new_data = []
        ts = int(time.time() * 1000)
        for dev_id in device_ids:
            new_data.append({
                "deviceId": dev_id,
                "temperature": round(random.uniform(20.0, 30.0), 2),
                "ts": ts
            })
        data = new_data
        time.sleep(1)

@app.route('/api/devices/data')
def get_data():
    return jsonify(data)

if __name__ == '__main__':
    # Запускаем генерацию данных в отдельном потоке
    thread = threading.Thread(target=generate_data)
    thread.daemon = True
    thread.start()

    app.run(port=5000)