from datetime import datetime, timezone
from decimal import Decimal
import uuid
from collections import defaultdict

# 模拟数据库 - 使用内存字典
users_data = {}
transactions_data = {}


# 初始化一些测试数据
def init_mock_data():
    """初始化一些模拟数据用于测试"""
    # 添加测试用户
    test_users = [
        {
            'UserID': 'USER_001',
            'CardNumber': 'CARD_001',
            'PhoneNumber': '1234567890',
            'Email': 'user1@example.com',
            'Balance': Decimal('150.00'),
            'CreatedAt': '2025-01-15T10:00:00+00:00',
            'LastUpdated': '2025-11-10T10:00:00+00:00'
        },
        {
            'UserID': 'USER_002',
            'CardNumber': 'CARD_002',
            'PhoneNumber': '0987654321',
            'Email': 'user2@example.com',
            'Balance': Decimal('200.00'),
            'CreatedAt': '2025-02-20T10:00:00+00:00',
            'LastUpdated': '2025-11-10T10:00:00+00:00'
        },
        {
            'UserID': 'USER_003',
            'CardNumber': 'CARD_003',
            'PhoneNumber': '5555555555',
            'Email': 'user3@example.com',
            'Balance': Decimal('75.50'),
            'CreatedAt': '2025-03-10T10:00:00+00:00',
            'LastUpdated': '2025-11-10T10:00:00+00:00'
        }
    ]

    for user in test_users:
        users_data[user['UserID']] = user

    # 添加测试交易记录
    test_transactions = [
        {
            'TransactionID': str(uuid.uuid4()),
            'UserID': 'USER_001',
            'Amount': Decimal('100.00'),
            'Reason': 'Initial balance',
            'Timestamp': '2025-11-01T10:00:00+00:00',
            'BalanceAfter': Decimal('100.00')
        },
        {
            'TransactionID': str(uuid.uuid4()),
            'UserID': 'USER_001',
            'Amount': Decimal('50.00'),
            'Reason': 'Recharge',
            'Timestamp': '2025-11-05T14:30:00+00:00',
            'BalanceAfter': Decimal('150.00')
        },
        {
            'TransactionID': str(uuid.uuid4()),
            'UserID': 'USER_002',
            'Amount': Decimal('200.00'),
            'Reason': 'Initial balance',
            'Timestamp': '2025-11-02T09:00:00+00:00',
            'BalanceAfter': Decimal('200.00')
        },
        {
            'TransactionID': str(uuid.uuid4()),
            'UserID': 'USER_002',
            'Amount': Decimal('-30.00'),
            'Reason': 'Car wash service',
            'Timestamp': '2025-11-08T16:00:00+00:00',
            'BalanceAfter': Decimal('170.00')
        },
        {
            'TransactionID': str(uuid.uuid4()),
            'UserID': 'USER_003',
            'Amount': Decimal('75.50'),
            'Reason': 'Initial balance',
            'Timestamp': '2025-11-03T11:00:00+00:00',
            'BalanceAfter': Decimal('75.50')
        }
    ]

    for tx in test_transactions:
        transactions_data[tx['TransactionID']] = tx


# 初始化模拟数据
init_mock_data()


def get_total_users():
    """统计 Users 表总人数"""
    return len(users_data)


def get_active_users_this_month():
    """统计本月活跃会员（有交易的用户数）"""
    this_month = datetime.now().strftime("%Y-%m")
    active_users = set()
    for tx in transactions_data.values():
        if tx["Timestamp"].startswith(this_month):
            active_users.add(tx["UserID"])
    return len(active_users)


def get_recharge_and_consume_this_month():
    """统计本月充值额、消费额"""
    this_month = datetime.now().strftime("%Y-%m")
    recharge_sum, consume_sum = Decimal("0"), Decimal("0")
    for tx in transactions_data.values():
        if tx["Timestamp"].startswith(this_month):
            amount = Decimal(str(tx["Amount"]))
            if amount > 0:
                recharge_sum += amount
            else:
                consume_sum += -amount
    return float(recharge_sum), float(consume_sum)


def get_recent_transactions(limit=10):
    """获取最新的 N 条记录"""
    try:
        items = list(transactions_data.values())
        # 按时间戳排序
        items.sort(key=lambda x: x["Timestamp"], reverse=True)
        return items[:limit]
    except Exception as e:
        print(f"Failed to fetch transactions: {e}")
        return []


def add_new_user(user_id, card_number, phone_number=None, email=None, initial_balance=0):
    """添加新用户"""
    current_time = datetime.now(timezone.utc).isoformat()
    try:
        # 检查用户是否已存在
        if user_id in users_data:
            print(f"User {user_id} already exists")
            return False

        # 添加新用户
        users_data[user_id] = {
            'UserID': user_id,
            'CardNumber': card_number,
            'PhoneNumber': phone_number if phone_number else None,
            'Email': email if email else None,
            'Balance': Decimal(str(initial_balance)),
            'CreatedAt': current_time,
            'LastUpdated': current_time
        }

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

    except Exception as e:
        print(f"Failed to add user: {e}")
        return False


def record_transaction(user_id, amount, reason, balance_after):
    """记录交易"""
    transaction_id = str(uuid.uuid4())
    timestamp = datetime.now(timezone.utc).isoformat()

    try:
        transactions_data[transaction_id] = {
            'TransactionID': transaction_id,
            'UserID': user_id,
            'Amount': Decimal(str(amount)),
            'Reason': reason,
            'Timestamp': timestamp,
            'BalanceAfter': Decimal(str(balance_after))
        }
        return transaction_id
    except Exception as e:
        print(f"Failed to record transaction: {e}")
        return None


def update_balance(user_id, change, reason):
    """更新用户余额并记录交易"""
    timestamp = datetime.now(timezone.utc).isoformat()

    try:
        # 获取当前用户数据
        if user_id not in users_data:
            print(f"User {user_id} does not exist")
            return None

        current_balance = users_data[user_id].get('Balance', Decimal('0'))
        new_balance = current_balance + Decimal(str(change))

        # 检查余额是否为负
        if new_balance < 0:
            print(f"Transaction would result in negative balance: {new_balance}")
            return None

        # 更新用户余额
        users_data[user_id]['Balance'] = new_balance
        users_data[user_id]['LastUpdated'] = timestamp

        # 记录交易
        transaction_id = record_transaction(user_id, change, reason, new_balance)

        print(f"User {user_id} balance updated: {change:+}, current balance: {new_balance}")
        return {'new_balance': new_balance, 'transaction_id': transaction_id}

    except Exception as e:
        print(f"Failed to update balance: {e}")
        return None


def get_user_info(user_id):
    """获取用户信息"""
    try:
        if user_id in users_data:
            return users_data[user_id]
        else:
            print(f"User {user_id} not found")
            return None
    except Exception as e:
        print(f"Failed to get user info: {e}")
        return None


def get_all_transactions(limit=50):
    """获取所有最近的交易记录"""
    try:
        transactions = list(transactions_data.values())
        # 按时间戳排序（最新的在前）
        transactions.sort(key=lambda x: x['Timestamp'], reverse=True)
        return transactions[:limit]
    except Exception as e:
        print(f"Failed to get all transactions: {e}")
        return []


def check_balance(user_id):
    """检查用户余额"""
    user = get_user_info(user_id)
    if user:
        balance = float(user['Balance'])
        print(f"User {user_id} current balance: {balance}")
        return balance
    return 0


def get_users_paginated(page=1, per_page=10):
    """分页获取用户列表"""
    try:
        all_users = list(users_data.values())
        total_count = len(all_users)

        # 计算分页参数
        start_index = (page - 1) * per_page
        has_prev = page > 1
        has_next = start_index + per_page < total_count

        # 排序并分页
        users_list = sorted(all_users, key=lambda x: x.get('CreatedAt', ''), reverse=True)
        paginated_users = users_list[start_index:start_index + per_page]

        return paginated_users, total_count, has_next, has_prev

    except Exception as e:
        print(f"Failed to get paginated users: {e}")
        return [], 0, False, False


def search_users(search_term, page=1, per_page=10):
    """搜索用户 (按UserID或PhoneNumber)"""
    try:
        all_users = list(users_data.values())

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
    """获取某个用户的最近交易记录"""
    try:
        user_txs = [tx for tx in transactions_data.values() if tx['UserID'] == user_id]
        # 按时间戳倒序排序
        user_txs.sort(key=lambda x: x['Timestamp'], reverse=True)
        return user_txs[:limit]
    except Exception as e:
        print(f"Failed to get transactions for {user_id}: {e}")
        return []


def get_user_by_id(user_id: str):
    """通过 UserID 获取用户"""
    return users_data.get(user_id)


def get_user_by_phone(phone: str):
    """通过电话号码获取用户"""
    for user in users_data.values():
        if user.get('PhoneNumber') == phone:
            return user
    return None