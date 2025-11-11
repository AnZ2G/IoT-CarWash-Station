from flask import Flask, render_template, request, redirect, url_for, flash, jsonify
# import db
#
import mock_db as db

app = Flask(__name__)
app.secret_key = "your-secret-key"   # Bootstrap 的 flash message 需要

@app.route("/")
def overview():
    total_users = db.get_total_users()
    active_users = db.get_active_users_this_month()
    recharge_sum, consume_sum = db.get_recharge_and_consume_this_month()
    recent_tx = db.get_recent_transactions(10)

    return render_template(
        "overview.html",
        total_users=total_users,
        active_users=active_users,
        recharge_sum=recharge_sum,
        consume_sum=consume_sum,
        recent_tx=recent_tx,
    )

# Member Management 页面
@app.route("/members", methods=["GET"])
def members():
    # 查询最近 10 条 transaction
    recent_ops = db.get_recent_transactions(limit=10)
    return render_template("members.html", recent_ops=recent_ops)


@app.route("/add_member", methods=["POST"])
def add_member():
    user_id = request.form.get("user_id")
    card_number = request.form.get("card_number")
    phone = request.form.get("phone")
    email = request.form.get("email")
    balance = request.form.get("balance", 0)

    # 检查必填字段
    if not user_id or not card_number or balance is None:
        flash("用户ID、卡号 和 余额为必填项", "danger")
        return redirect(url_for("members"))

    # 转换余额为数字
    try:
        balance = float(balance)
    except ValueError:
        flash("余额必须是数字", "danger")
        return redirect(url_for("members"))

    # 调用数据库操作函数
    success = db.add_new_user(user_id, card_number, phone, email, balance)
    if success:
        flash(f"用户 {user_id} 添加成功", "success")
    else:
        flash(f"用户 {user_id} 添加失败（可能用户或卡号已存在）", "danger")

    return redirect(url_for("members"))


@app.route("/recharge", methods=["POST"])
def recharge():
    user_id = request.form.get("user_id")
    amount = request.form.get("amount")

    if not user_id or not amount:
        flash("UserID 和充值金额必填", "danger")
        return redirect(url_for("members"))

    result = db.update_balance(user_id, int(amount), "Manual recharge")
    if result:
        flash(f"用户 {user_id} 成功充值 {amount}", "success")
    else:
        flash(f"充值失败，用户不存在或余额错误", "danger")

    return redirect(url_for("members"))


@app.route("/all_members")
def all_members():
    search = request.args.get("search")
    search_type = request.args.get("search_type", "fuzzy")  # 默认模糊搜索
    page = int(request.args.get("page", 1))
    per_page = 10

    if search:
        if search_type == "id":
            # 精确查 UserID
            user = db.get_user_by_id(search)
            users = [user] if user else []
            total_count = len(users)
            has_next = has_prev = False
        elif search_type == "phone":
            # 精确查 PhoneNumber
            user = db.get_user_by_phone(search)
            users = [user] if user else []
            total_count = len(users)
            has_next = has_prev = False
        else:
            # 模糊搜索（来自搜索框）
            users, total_count, has_next, has_prev = db.search_users(search, page, per_page)

        user_transactions = []
        if len(users) == 1:
            user_id = users[0].get("UserID")
            user_transactions = db.get_user_transactions(user_id, limit=10)
    else:
        users, total_count, has_next, has_prev = db.get_users_paginated(page, per_page)
        user_transactions = []

    total_pages = (total_count + per_page - 1) // per_page if total_count > 0 else 1

    return render_template(
        "all_members.html",
        users=users,
        current_page=page,
        total_pages=total_pages,
        has_next=has_next,
        has_prev=has_prev,
        search=search,
        total_count=total_count,
        user_transactions=user_transactions,
    )


if __name__ == "__main__":
    app.run(debug=True)
