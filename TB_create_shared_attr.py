import requests

TB_HOST = "https://thingsboard.cloud"
USERNAME = "dkogan@gti-usa.net"
PASSWORD = "GTI2024"

# 1. Логинимся, получаем JWT
resp = requests.post(f"{TB_HOST}/api/auth/login", json={
    "username": USERNAME,
    "password": PASSWORD
})
resp.raise_for_status()
token = resp.json()["token"]
headers = {"X-Authorization": f"Bearer {token}"}

# 2. Получаем список устройств профиля Pump
resp = requests.get(
    f"{TB_HOST}/api/tenant/devices",
    params={"pageSize": 100, "page": 0, "type": "Pump"},
    headers=headers
)
resp.raise_for_status()
devices = resp.json()["data"]

DEFAULTS = {
    "email": "",
    "jackSerialNumber": "",
    "projectName": "",
    "strandDiameter": 0.5,
    "requiredPressure": 9150,
    "projectId": "",
    "pourId": "",
    "stressNumber": 0,
    "companyName": ""
}

for dev in devices:
    device_id = dev["id"]["id"]
    device_name = dev["name"]

    # 3. Проверяем, есть ли уже shared-атрибуты у устройства
    resp = requests.get(
        f"{TB_HOST}/api/plugins/telemetry/DEVICE/{device_id}/values/attributes/SHARED_SCOPE",
        headers=headers
    )
    resp.raise_for_status()
    existing_keys = {a["key"] for a in resp.json()}

    if "email" in existing_keys:
        print(f"{device_name}: already has attributes, skipping")
        continue

    # 4. Формируем полный набор дефолтов + реальное имя устройства
    payload = dict(DEFAULTS)
    payload["deviceName"] = device_name

    resp = requests.post(
        f"{TB_HOST}/api/plugins/telemetry/DEVICE/{device_id}/SHARED_SCOPE",
        json=payload,
        headers=headers
    )
    resp.raise_for_status()
    print(f"{device_name}: attributes backfilled")