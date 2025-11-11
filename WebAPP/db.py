import boto3
from datetime import datetime, timezone
from decimal import Decimal
import uuid
from boto3.dynamodb.conditions import Key
from boto3.dynamodb.conditions import Attr
from collections import defaultdict

dynamodb = boto3.resource("dynamodb", region_name="ca-central-1")
users_table = dynamodb.Table("Users")
transactions_table = dynamodb.Table("Transactions")

def get_total_users():
    """统计 Users 表总人数"""
    response = users_table.scan(Select="COUNT")
    return response["Count"]

def get_active_users_this_month():
    """统计本月活跃会员（有交易的用户数）"""
    # 全表扫描（可以优化为 GSI 查询）
    response = transactions_table.scan()
    items = response.get("Items", [])
    this_month = datetime.now().strftime("%Y-%m")
    active_users = set()
    for tx in items:
        if tx["Timestamp"].startswith(this_month):
            active_users.add(tx["UserID"])
    return len(active_users)

def get_recharge_and_consume_this_month():
    """统计本月充值额、消费额"""
    response = transactions_table.scan()
    items = response.get("Items", [])
    this_month = datetime.now().strftime("%Y-%m")
    recharge_sum, consume_sum = Decimal("0"), Decimal("0")
    for tx in items:
        if tx["Timestamp"].startswith(this_month):
            amount = Decimal(str(tx["Amount"]))
            if amount > 0:
                recharge_sum += amount
            else:
                consume_sum += -amount
    return float(recharge_sum), float(consume_sum)

def get_recent_transactions(limit=10):
    """从 transaction 表获取最新的 N 条记录"""
    try:
        resp = transactions_table.scan()
        items = resp.get("Items", [])
        # 按时间戳排序
        items.sort(key=lambda x: x["Timestamp"], reverse=True)
        return items[:limit]
    except Exception as e:
        print(f"Failed to fetch transactions: {e}")
        return []

def add_new_user(user_id, card_number, phone_number=None, email=None, initial_balance=0):
    """添加新用户到 DynamoDB"""
    current_time = datetime.now(timezone.utc).isoformat()
    try:
        # 检查是否已有相同用户或卡号
        # （假设UserID是主键，如果卡号需要唯一，可在前端或逻辑层防重复）
        users_table.put_item(
            Item={
                'UserID': user_id,
                'CardNumber': card_number,
                'PhoneNumber': phone_number if phone_number else None,
                'Email': email if email else None,
                'Balance': Decimal(str(initial_balance)),
                'CreatedAt': current_time,
                'LastUpdated': current_time
            },
            ConditionExpression='attribute_not_exists(UserID)'  # 避免重复添加同一用户
        )

        # 若初始余额 > 0，则添加交易记录
        if initial_balance > 0:
            record_transaction(
                user_id=user_id,
                amount=Decimal(str(initial_balance)),
                reason='Initial balance',
                balance_after=Decimal(str(initial_balance))
            )

        print(f"User {user_id} added successfully with card {card_number}")
        return True

    except dynamodb.meta.client.exceptions.ConditionalCheckFailedException:
        print(f"User {user_id} already exists")
        return False
    except Exception as e:
        print(f"Failed to add user: {e}")
        return False


def record_transaction(user_id, amount, reason, balance_after):
    """Record a transaction in the transactions table"""
    transaction_id = str(uuid.uuid4())
    timestamp = datetime.now(timezone.utc).isoformat()

    try:
        transactions_table.put_item(
            Item={
                'TransactionID': transaction_id,
                'UserID': user_id,
                'Amount': Decimal(str(amount)),
                'Reason': reason,
                'Timestamp': timestamp,
                'BalanceAfter': Decimal(str(balance_after))
            }
        )
        return transaction_id
    except Exception as e:
        print(f"Failed to record transaction: {e}")
        return None


def update_balance(user_id, change, reason):
    """Update user balance and record transaction"""
    timestamp = datetime.now(timezone.utc).isoformat()

    try:
        # Get current user data
        current_user = users_table.get_item(Key={'UserID': user_id})
        if 'Item' not in current_user:
            print(f"User {user_id} does not exist")
            return None

        current_balance = current_user['Item'].get('Balance', Decimal('0'))
        new_balance = current_balance + Decimal(str(change))

        # Check for negative balance
        if new_balance < 0:
            print(f"Transaction would result in negative balance: {new_balance}")
            return None

        # Update user balance
        users_table.update_item(
            Key={'UserID': user_id},
            UpdateExpression="SET Balance = :new_balance, LastUpdated = :timestamp",
            ExpressionAttributeValues={
                ':new_balance': new_balance,
                ':timestamp': timestamp
            }
        )

        # Record transaction
        transaction_id = record_transaction(user_id, change, reason, new_balance)

        print(f"User {user_id} balance updated: {change:+}, current balance: {new_balance}")
        return {'new_balance': new_balance, 'transaction_id': transaction_id}

    except Exception as e:
        print(f"Failed to update balance: {e}")
        return None


def get_user_info(user_id):
    """Get user information from database"""
    try:
        response = users_table.get_item(Key={'UserID': user_id})
        if 'Item' in response:
            return response['Item']
        else:
            print(f"User {user_id} not found")
            return None
    except Exception as e:
        print(f"Failed to get user info: {e}")
        return None


# def get_user_transactions(user_id, limit=10):
#     """Get transaction history for a specific user"""
#     try:
#         response = transactions_table.query(
#             IndexName='UserID-Timestamp-index',
#             KeyConditionExpression='UserID = :user_id',
#             ExpressionAttributeValues={':user_id': user_id},
#             ScanIndexForward=False,  # Get newest first
#             Limit=limit
#         )
#         return response['Items']
#     except Exception as e:
#         print(f"Failed to get transactions: {e}")
#         return []


def get_all_transactions(limit=50):
    """Get all recent transactions across all users"""
    try:
        response = transactions_table.scan(Limit=limit)
        # Sort by timestamp (newest first)
        transactions = sorted(response['Items'],
                              key=lambda x: x['Timestamp'],
                              reverse=True)
        return transactions
    except Exception as e:
        print(f"Failed to get all transactions: {e}")
        return []


def check_balance(user_id):
    """Check user balance"""
    user = get_user_info(user_id)
    if user:
        balance = float(user['Balance'])
        print(f"User {user_id} current balance: {balance}")
        return balance
    return 0


def get_users_paginated(page=1, per_page=10):
    """
    分页获取用户列表
    返回: (users_list, total_count, has_next, has_prev)
    """
    try:
        # 首先获取总数
        count_response = users_table.scan(Select="COUNT")
        total_count = count_response["Count"]

        # 计算分页参数
        start_index = (page - 1) * per_page
        has_prev = page > 1
        has_next = start_index + per_page < total_count

        # 获取用户数据 (DynamoDB的分页比较复杂，这里使用scan)
        response = users_table.scan()
        all_users = response.get("Items", [])

        # 处理分页 (在内存中分页，对于大量数据需要优化)
        users_list = sorted(all_users, key=lambda x: x.get('CreatedAt', ''), reverse=True)
        paginated_users = users_list[start_index:start_index + per_page]

        return paginated_users, total_count, has_next, has_prev

    except Exception as e:
        print(f"Failed to get paginated users: {e}")
        return [], 0, False, False


def search_users(search_term, page=1, per_page=10):
    """
    搜索用户 (按UserID或PhoneNumber)
    """
    try:
        response = users_table.scan()
        all_users = response.get("Items", [])

        # 过滤用户
        filtered_users = []
        search_lower = search_term.lower()
        for user in all_users:
            user_id = str(user.get('UserID', '')).lower()
            phone = str(user.get('PhoneNumber', '')).lower()
            if search_lower in user_id or search_lower in phone:
                filtered_users.append(user)

        # 计算分页
        total_count = len(filtered_users)
        start_index = (page - 1) * per_page
        has_prev = page > 1
        has_next = start_index + per_page < total_count

        # 排序并分页
        filtered_users = sorted(filtered_users, key=lambda x: x.get('CreatedAt', ''), reverse=True)
        paginated_users = filtered_users[start_index:start_index + per_page]

        return paginated_users, total_count, has_next, has_prev

    except Exception as e:
        print(f"Failed to search users: {e}")
        return [], 0, False, False

def get_user_transactions(user_id, limit=10):
    """
    获取某个用户的最近交易记录（按 Timestamp 倒序）
    """
    try:
        response = transactions_table.query(
            IndexName="UserID-Timestamp-index",   # 用 GSI
            KeyConditionExpression=Key("UserID").eq(user_id),
            ScanIndexForward=False,              # 倒序（最新在前）
            Limit=limit
        )
        return response.get("Items", [])
    except Exception as e:
        print(f"Failed to get transactions for {user_id}: {e}")
        return []


def get_user_by_id(user_id: str):
    table = dynamodb.Table("Users")
    response = table.get_item(Key={"UserID": user_id})
    return response.get("Item")


def get_user_by_phone(phone: str):
    table = dynamodb.Table("Users")
    response = table.scan(
        FilterExpression=Attr("PhoneNumber").eq(phone)
    )
    items = response.get("Items", [])
    return items[0] if items else None
