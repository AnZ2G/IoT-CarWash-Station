import pandas as pd
import boto3
from datetime import datetime, timezone
from decimal import Decimal
from openpyxl import load_workbook

# === 配置区 ===
excel_path = "users.xlsx"              # Excel 文件路径
table_name = "Users"   # DynamoDB 表名
include_created_at = True              # 是否生成 CreatedAt 字段
target_length = 10                     # UserID 不足10位则补零
region_name = "ca-central-1"           # AWS 区域
batch_size = 25                        # DynamoDB 最大批量写入限制

# === 初始化 DynamoDB ===
dynamodb = boto3.resource("dynamodb", region_name=region_name)
table = dynamodb.Table(table_name)

# === 读取 Excel ===
# df = pd.read_excel(excel_path, dtype=str, engine="openpyxl", keep_default_na=False)

wb = load_workbook("users.xlsx", data_only=True)
sheet = wb.active
data = sheet.values
columns = next(data)
df = pd.DataFrame(data, columns=[str(c).strip() for c in columns])

# 然后另存为干净版本
df.to_excel("users_clean.xlsx", index=False)
df.columns = [c.strip() for c in df.columns]  # 去掉列名空格

# === 当前 UTC 时间 ===
current_time = datetime.now(timezone.utc).isoformat()

# === 构造待写入记录 ===
records = []
for _, row in df.iterrows():
    user_id = str(row.get("Card Unique Identifier(Required)", "")).strip()
    card_number = str(row.get("Display Card Number", "")).strip()
    phone = str(row.get("Mobile Phone Number", "")).strip()
    email = str(row.get("E-Mail Address", "")).strip()
    balance_str = str(row.get("Card Credit", "0")).strip()

    # UserID 不足10位补0
    if user_id.isdigit() and len(user_id) < target_length:
        user_id = user_id.zfill(target_length)

    # 转换余额
    try:
        balance = Decimal(str(float(balance_str)))
    except ValueError:
        balance = Decimal("0")

    # 构建 DynamoDB Item
    item = {
        "UserID": user_id,
        "CardNumber": card_number,
        "PhoneNumber": phone,
        "Email": email,
        "Balance": balance,
        "LastUpdated": current_time
    }

    if include_created_at:
        item["CreatedAt"] = current_time

    records.append(item)

print(f"从 Excel 读取 {len(records)} 条记录，准备写入 DynamoDB...")

# === 批量写入 DynamoDB ===
def batch_write(items):
    with table.batch_writer() as batch:
        for i in items:
            batch.put_item(Item=i)

# 拆分成多批写入
for i in range(0, len(records), batch_size):
    batch = records[i:i+batch_size]
    batch_write(batch)
    print(f"已写入 {len(batch)} 条记录 ({i+len(batch)}/{len(records)})")

print(f"🎉 全部完成！共导入 {len(records)} 条记录到表：{table_name}")
